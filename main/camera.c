/**
 * OV5640 MIPI CSI Camera Driver Implementation for ESP32-P4
 *
 * Camera pipeline:
 *   OV5640 (RAW8) → MIPI CSI-2 → ISP (demosaic → RGB565) → DMA → PSRAM
 *   PSRAM frame → HW JPEG encoder → JPEG buffer
 */

#include "camera.h"
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_cache.h"
#include "esp_ldo_regulator.h"
#include "driver/i2c_master.h"
#include "driver/isp.h"
#include "driver/jpeg_encode.h"
#include "esp_cam_ctlr_csi.h"
#include "esp_cam_ctlr.h"
#include "esp_cam_sensor.h"
#include "esp_cam_sensor_detect.h"
#include "esp_sccb_i2c.h"
#include "esp_attr.h"

static const char *TAG = "CAMERA";

// MIPI CSI LDO channel for 2.5V PHY power (ESP32-P4 internal LDO)
#define MIPI_CSI_LDO_CHAN_ID    3
#define MIPI_CSI_LDO_VOLTAGE_MV 2500

// JPEG output buffer size (generous — JPEG is always smaller than raw frame)
#define JPEG_BUF_SIZE_FACTOR    2  // frame_size / factor

// CSI lane bit rate default (Mbps) if sensor format doesn't specify
#define CSI_LANE_BITRATE_DEFAULT_MBPS 200

// Camera state
static struct {
    // Hardware handles
    esp_ldo_channel_handle_t ldo_handle;
    i2c_master_bus_handle_t  i2c_bus;
    esp_sccb_io_handle_t     sccb_handle;
    esp_cam_sensor_device_t *sensor;
    isp_proc_handle_t        isp_proc;
    esp_cam_ctlr_handle_t    csi_ctlr;
    jpeg_encoder_handle_t    jpeg_enc;

    // Frame buffers (PSRAM, cache-line aligned)
    uint8_t  *frame_buf;
    uint32_t  frame_buf_size;
    uint8_t  *jpeg_work_buf;
    uint32_t  jpeg_work_buf_size;

    // Frame synchronisation (ISR → task)
    SemaphoreHandle_t frame_done;     // Binary: ISR gives when DMA fills our buffer

    // Motion capture
    uint8_t  *motion_jpeg;
    uint32_t  motion_jpeg_size;
    SemaphoreHandle_t motion_mutex;
    TaskHandle_t      motion_task;

    // Serialises camera_capture_jpeg() calls
    SemaphoreHandle_t capture_mutex;

    // Config cache
    int  h_res;
    int  v_res;
    int  jpeg_quality;
    bool initialized;
} s_cam;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static esp_err_t init_mipi_ldo(void)
{
    esp_ldo_channel_config_t ldo_cfg = {
        .chan_id = MIPI_CSI_LDO_CHAN_ID,
        .voltage_mv = MIPI_CSI_LDO_VOLTAGE_MV,
    };
    esp_err_t ret = esp_ldo_acquire_channel(&ldo_cfg, &s_cam.ldo_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure MIPI CSI LDO: %s", esp_err_to_name(ret));
    }
    return ret;
}

static esp_err_t init_sensor(int scl_gpio, int sda_gpio, int reset_gpio, int pwdn_gpio)
{
    // 1. Create I2C master bus for SCCB communication
    i2c_master_bus_config_t i2c_conf = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .sda_io_num = sda_gpio,
        .scl_io_num = scl_gpio,
        .i2c_port   = I2C_NUM_0,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&i2c_conf, &s_cam.i2c_bus),
                        TAG, "I2C bus init failed");

    // 2. Sensor config — SCCB handle will be set per-detect-entry below
    esp_cam_sensor_config_t sensor_cfg = {
        .reset_pin   = reset_gpio,
        .pwdn_pin    = pwdn_gpio,
        .xclk_pin    = -1,
    };

    // 3. Iterate auto-detect linker section, creating SCCB I/O handle for each
    for (esp_cam_sensor_detect_fn_t *p = &__esp_cam_sensor_detect_fn_array_start;
         p < &__esp_cam_sensor_detect_fn_array_end; ++p) {
        if (p->port != ESP_CAM_SENSOR_MIPI_CSI) continue;

        sccb_i2c_config_t i2c_cfg = {
            .scl_speed_hz   = 100000,
            .device_address = p->sccb_addr,
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        };
        ESP_RETURN_ON_ERROR(sccb_new_i2c_io(s_cam.i2c_bus, &i2c_cfg, &sensor_cfg.sccb_handle),
                            TAG, "SCCB IO create failed");

        sensor_cfg.sensor_port = p->port;
        s_cam.sensor = p->detect(&sensor_cfg);
        if (s_cam.sensor) {
            s_cam.sccb_handle = sensor_cfg.sccb_handle;
            ESP_LOGI(TAG, "Detected sensor: %s",
                     esp_cam_sensor_get_name(s_cam.sensor));
            break;
        }
        esp_sccb_del_i2c_io(sensor_cfg.sccb_handle);
    }
    if (!s_cam.sensor) {
        ESP_LOGE(TAG, "No MIPI CSI camera sensor detected — check wiring & GPIO");
        return ESP_ERR_NOT_FOUND;
    }

    // 4. Query available formats and pick one matching our resolution
    esp_cam_sensor_format_array_t fmt_array = {};
    ESP_RETURN_ON_ERROR(esp_cam_sensor_query_format(s_cam.sensor, &fmt_array),
                        TAG, "Failed to query sensor formats");

    const esp_cam_sensor_format_t *chosen = NULL;
    for (int i = 0; i < (int)fmt_array.count; i++) {
        const esp_cam_sensor_format_t *f = &fmt_array.format_array[i];
        if (f->port == ESP_CAM_SENSOR_MIPI_CSI &&
            f->width == s_cam.h_res && f->height == s_cam.v_res) {
            chosen = f;
            break;
        }
    }

    // Fallback: first MIPI format available
    if (!chosen) {
        for (int i = 0; i < (int)fmt_array.count; i++) {
            if (fmt_array.format_array[i].port == ESP_CAM_SENSOR_MIPI_CSI) {
                chosen = &fmt_array.format_array[i];
                s_cam.h_res = chosen->width;
                s_cam.v_res = chosen->height;
                ESP_LOGW(TAG, "Requested resolution unavailable, using %dx%d",
                         s_cam.h_res, s_cam.v_res);
                break;
            }
        }
    }
    if (!chosen) {
        ESP_LOGE(TAG, "No suitable MIPI CSI format found");
        return ESP_ERR_NOT_SUPPORTED;
    }

    ESP_LOGI(TAG, "Sensor format: %s (%dx%d @ %dfps)",
             chosen->name, chosen->width, chosen->height, chosen->fps);

    ESP_RETURN_ON_ERROR(esp_cam_sensor_set_format(s_cam.sensor, chosen),
                        TAG, "Failed to set sensor format");

    return ESP_OK;
}

static esp_err_t init_isp(void)
{
    // Retrieve the format that was actually configured
    esp_cam_sensor_format_t cur_fmt = {};
    ESP_RETURN_ON_ERROR(esp_cam_sensor_get_format(s_cam.sensor, &cur_fmt),
                        TAG, "Failed to get sensor format");

    // Map sensor pixel format → ISP input colour type
    isp_color_t isp_in;
    switch (cur_fmt.format) {
    case ESP_CAM_SENSOR_PIXFORMAT_RAW8:      isp_in = ISP_COLOR_RAW8;   break;
    case ESP_CAM_SENSOR_PIXFORMAT_RAW10:     isp_in = ISP_COLOR_RAW10;  break;
    case ESP_CAM_SENSOR_PIXFORMAT_RAW12:     isp_in = ISP_COLOR_RAW12;  break;
    case ESP_CAM_SENSOR_PIXFORMAT_YUV422:
    case ESP_CAM_SENSOR_PIXFORMAT_YUV422_YUYV:
        isp_in = ISP_COLOR_YUV422; break;
    case ESP_CAM_SENSOR_PIXFORMAT_RGB565:
    case ESP_CAM_SENSOR_PIXFORMAT_RGB565_BE:
        isp_in = ISP_COLOR_RGB565; break;
    default:
        ESP_LOGW(TAG, "Unknown sensor pixfmt %d, assuming RAW8", cur_fmt.format);
        isp_in = ISP_COLOR_RAW8;
        break;
    }

    // For RAW input use ISP demosaic → RGB565.
    // For YUV/RGB input bypass ISP (still mandatory to create ISP handle).
    bool bypass = (isp_in == ISP_COLOR_YUV422 || isp_in == ISP_COLOR_RGB565);
    isp_color_t isp_out = bypass ? isp_in : ISP_COLOR_RGB565;

    bool line_sync = cur_fmt.mipi_info.line_sync_en;

    esp_isp_processor_cfg_t isp_cfg = {
        .clk_hz               = 120 * 1000 * 1000,
        .input_data_source     = ISP_INPUT_DATA_SOURCE_CSI,
        .input_data_color_type = isp_in,
        .output_data_color_type = isp_out,
        .has_line_start_packet = line_sync,
        .has_line_end_packet   = line_sync,
        .h_res = (uint32_t)s_cam.h_res,
        .v_res = (uint32_t)s_cam.v_res,
    };

    ESP_RETURN_ON_ERROR(esp_isp_new_processor(&isp_cfg, &s_cam.isp_proc),
                        TAG, "ISP init failed");
    ESP_RETURN_ON_ERROR(esp_isp_enable(s_cam.isp_proc),
                        TAG, "ISP enable failed");

    ESP_LOGI(TAG, "ISP initialised (bypass=%d, in=%d out=%d)", bypass, isp_in, isp_out);
    return ESP_OK;
}

static bool IRAM_ATTR csi_trans_finished_cb(esp_cam_ctlr_handle_t handle,
                                             esp_cam_ctlr_trans_t *trans,
                                             void *user_data)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_cam.frame_done, &woken);
    return woken == pdTRUE;
}

static esp_err_t init_csi_controller(void)
{
    esp_cam_sensor_format_t cur_fmt = {};
    esp_cam_sensor_get_format(s_cam.sensor, &cur_fmt);

    // Determine CSI colour types (must match ISP in/out)
    cam_ctlr_color_t csi_in, csi_out;
    switch (cur_fmt.format) {
    case ESP_CAM_SENSOR_PIXFORMAT_RAW10:
        csi_in = CAM_CTLR_COLOR_RAW10;
        csi_out = CAM_CTLR_COLOR_RGB565;
        break;
    case ESP_CAM_SENSOR_PIXFORMAT_YUV422:
    case ESP_CAM_SENSOR_PIXFORMAT_YUV422_YUYV:
        csi_in = CAM_CTLR_COLOR_YUV422;
        csi_out = CAM_CTLR_COLOR_YUV422;
        break;
    case ESP_CAM_SENSOR_PIXFORMAT_RGB565:
    case ESP_CAM_SENSOR_PIXFORMAT_RGB565_BE:
        csi_in = CAM_CTLR_COLOR_RGB565;
        csi_out = CAM_CTLR_COLOR_RGB565;
        break;
    default: // RAW8 fallback
        csi_in = CAM_CTLR_COLOR_RAW8;
        csi_out = CAM_CTLR_COLOR_RGB565;
        break;
    }

    uint32_t lane_bitrate = CSI_LANE_BITRATE_DEFAULT_MBPS;
    uint8_t  lane_num = 2;
    if (cur_fmt.mipi_info.mipi_clk) {
        lane_bitrate = cur_fmt.mipi_info.mipi_clk / 1000000;
    }
    if (cur_fmt.mipi_info.lane_num) {
        lane_num = cur_fmt.mipi_info.lane_num;
    }

    esp_cam_ctlr_csi_config_t csi_cfg = {
        .ctlr_id            = 0,
        .h_res              = (uint32_t)s_cam.h_res,
        .v_res              = (uint32_t)s_cam.v_res,
        .lane_bit_rate_mbps = lane_bitrate,
        .input_data_color_type  = csi_in,
        .output_data_color_type = csi_out,
        .data_lane_num      = lane_num,
        .byte_swap_en       = false,
        .queue_items        = 1,
    };

    ESP_RETURN_ON_ERROR(esp_cam_new_csi_ctlr(&csi_cfg, &s_cam.csi_ctlr),
                        TAG, "CSI controller init failed");

    esp_cam_ctlr_evt_cbs_t csi_cbs = {
        .on_trans_finished = csi_trans_finished_cb,
    };
    ESP_RETURN_ON_ERROR(esp_cam_ctlr_register_event_callbacks(s_cam.csi_ctlr, &csi_cbs, NULL),
                        TAG, "CSI register callbacks failed");

    ESP_RETURN_ON_ERROR(esp_cam_ctlr_enable(s_cam.csi_ctlr),
                        TAG, "CSI enable failed");
    ESP_RETURN_ON_ERROR(esp_cam_ctlr_start(s_cam.csi_ctlr),
                        TAG, "CSI start failed");

    ESP_LOGI(TAG, "CSI controller started (%d lanes, %lu Mbps)",
             lane_num, (unsigned long)lane_bitrate);
    return ESP_OK;
}

static esp_err_t init_jpeg_encoder(void)
{
    jpeg_encode_engine_cfg_t eng_cfg = {
        .timeout_ms = 100,
    };
    ESP_RETURN_ON_ERROR(jpeg_new_encoder_engine(&eng_cfg, &s_cam.jpeg_enc),
                        TAG, "JPEG encoder init failed");

    ESP_LOGI(TAG, "Hardware JPEG encoder ready");
    return ESP_OK;
}

static esp_err_t alloc_buffers(void)
{
    // Output is RGB565 (2 bytes/pixel) regardless of ISP path
    s_cam.frame_buf_size = (uint32_t)s_cam.h_res * s_cam.v_res * 2;
    // Align sizes to cache line boundary (64 B) — required by esp_cache_msync
    s_cam.frame_buf_size = (s_cam.frame_buf_size + 63) & ~(uint32_t)63;
    s_cam.jpeg_work_buf_size = s_cam.frame_buf_size / JPEG_BUF_SIZE_FACTOR;
    if (s_cam.jpeg_work_buf_size < 64 * 1024) {
        s_cam.jpeg_work_buf_size = 64 * 1024; // 64 KB minimum
    }
    s_cam.jpeg_work_buf_size = (s_cam.jpeg_work_buf_size + 63) & ~(uint32_t)63;

    // Cache-line aligned allocations in PSRAM
    s_cam.frame_buf = heap_caps_aligned_calloc(
        64, 1, s_cam.frame_buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_cam.jpeg_work_buf = heap_caps_aligned_calloc(
        64, 1, s_cam.jpeg_work_buf_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (!s_cam.frame_buf || !s_cam.jpeg_work_buf) {
        ESP_LOGE(TAG, "Failed to allocate frame buffers in PSRAM");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Buffers: frame=%luKB  jpeg_work=%luKB (PSRAM)",
             (unsigned long)s_cam.frame_buf_size / 1024,
             (unsigned long)s_cam.jpeg_work_buf_size / 1024);
    return ESP_OK;
}

// ---------------------------------------------------------------------------
// Motion capture background task
// ---------------------------------------------------------------------------

static void motion_capture_task(void *pvParameters)
{
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        uint8_t *jpeg_buf = NULL;
        uint32_t jpeg_size = 0;

        if (camera_capture_jpeg(&jpeg_buf, &jpeg_size) == ESP_OK) {
            xSemaphoreTake(s_cam.motion_mutex, portMAX_DELAY);
            free(s_cam.motion_jpeg);
            s_cam.motion_jpeg      = jpeg_buf;
            s_cam.motion_jpeg_size = jpeg_size;
            xSemaphoreGive(s_cam.motion_mutex);

            ESP_LOGI(TAG, "Motion capture saved (%lu bytes)",
                     (unsigned long)jpeg_size);
        } else {
            ESP_LOGW(TAG, "Motion capture failed");
        }
    }
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

esp_err_t camera_init(const camera_config_t *config)
{
    if (!config) return ESP_ERR_INVALID_ARG;

    memset(&s_cam, 0, sizeof(s_cam));
    s_cam.h_res        = config->h_res  > 0 ? config->h_res  : 640;
    s_cam.v_res        = config->v_res  > 0 ? config->v_res  : 480;
    s_cam.jpeg_quality = config->jpeg_quality > 0 ? config->jpeg_quality : 80;

    s_cam.capture_mutex = xSemaphoreCreateMutex();
    s_cam.motion_mutex  = xSemaphoreCreateMutex();
    s_cam.frame_done    = xSemaphoreCreateBinary();
    if (!s_cam.capture_mutex || !s_cam.motion_mutex || !s_cam.frame_done) {
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "Initialising camera (%dx%d, quality %d%%)",
             s_cam.h_res, s_cam.v_res, s_cam.jpeg_quality);

    // Step 1 — MIPI CSI PHY power (internal LDO → 2.5 V)
    ESP_RETURN_ON_ERROR(init_mipi_ldo(), TAG, "LDO init failed");

    // Step 2 — Detect & configure camera sensor via SCCB / I2C
    ESP_RETURN_ON_ERROR(init_sensor(config->sccb_scl_gpio,
                                    config->sccb_sda_gpio,
                                    config->reset_gpio,
                                    config->pwdn_gpio),
                        TAG, "Sensor init failed");

    // Step 3 — ISP (required even in bypass mode when using MIPI CSI)
    ESP_RETURN_ON_ERROR(init_isp(), TAG, "ISP init failed");

    // Step 4 — CSI camera controller
    ESP_RETURN_ON_ERROR(init_csi_controller(), TAG, "CSI init failed");

    // Step 5 — Hardware JPEG encoder
    ESP_RETURN_ON_ERROR(init_jpeg_encoder(), TAG, "JPEG init failed");

    // Step 6 — Allocate frame & JPEG work buffers in PSRAM
    ESP_RETURN_ON_ERROR(alloc_buffers(), TAG, "Buffer alloc failed");

    // Step 7 — Start sensor streaming
    int stream_enable = 1;
    ESP_RETURN_ON_ERROR(
        esp_cam_sensor_ioctl(s_cam.sensor, ESP_CAM_SENSOR_IOC_S_STREAM,
                             &stream_enable),
        TAG, "Failed to start sensor stream");

    // Step 8 — Create motion capture task
    xTaskCreate(motion_capture_task, "motion_cam", 8192, NULL, 4,
                &s_cam.motion_task);

    s_cam.initialized = true;
    ESP_LOGI(TAG, "Camera initialised successfully");
    return ESP_OK;
}

esp_err_t camera_capture_jpeg(uint8_t **jpeg_buf, uint32_t *jpeg_size)
{
    if (!s_cam.initialized) return ESP_ERR_INVALID_STATE;
    if (!jpeg_buf || !jpeg_size) return ESP_ERR_INVALID_ARG;

    xSemaphoreTake(s_cam.capture_mutex, portMAX_DELAY);

    // 1. Clear any stale semaphore, then enqueue our buffer.
    //    esp_cam_ctlr_receive() is non-blocking: it queues the buffer
    //    for the NEXT available DMA slot. The CSI driver fires
    //    on_trans_finished (→ frame_done semaphore) once our buffer
    //    has been filled and DMA has moved back to the backup buffer.
    xSemaphoreTake(s_cam.frame_done, 0);

    esp_cam_ctlr_trans_t trans = {
        .buffer = s_cam.frame_buf,
        .buflen = s_cam.frame_buf_size,
    };
    esp_err_t ret = esp_cam_ctlr_receive(s_cam.csi_ctlr, &trans, 5000);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Frame queue failed: %s", esp_err_to_name(ret));
        xSemaphoreGive(s_cam.capture_mutex);
        return ret;
    }

    // 2. Block until the CSI driver signals our buffer is ready.
    //    The driver also does esp_cache_msync on our buffer before
    //    calling the callback, so no manual cache invalidation needed.
    if (xSemaphoreTake(s_cam.frame_done, pdMS_TO_TICKS(5000)) != pdTRUE) {
        ESP_LOGW(TAG, "Frame receive timed out");
        xSemaphoreGive(s_cam.capture_mutex);
        return ESP_ERR_TIMEOUT;
    }

    // 3. Determine JPEG source format (matches ISP/CSI output)
    esp_cam_sensor_format_t cur_fmt = {};
    esp_cam_sensor_get_format(s_cam.sensor, &cur_fmt);

    jpeg_enc_input_format_t src_type;
    switch (cur_fmt.format) {
    case ESP_CAM_SENSOR_PIXFORMAT_YUV422:
    case ESP_CAM_SENSOR_PIXFORMAT_YUV422_YUYV:
        src_type = JPEG_ENCODE_IN_FORMAT_YUV422;
        break;
    default:
        src_type = JPEG_ENCODE_IN_FORMAT_RGB565;
        break;
    }

    jpeg_encode_cfg_t enc_cfg = {
        .src_type      = src_type,
        .sub_sample    = JPEG_DOWN_SAMPLING_YUV422,
        .image_quality = s_cam.jpeg_quality,
        .width         = (uint32_t)s_cam.h_res,
        .height        = (uint32_t)s_cam.v_res,
    };

    uint32_t out_size = 0;
    ret = jpeg_encoder_process(s_cam.jpeg_enc, &enc_cfg,
                               s_cam.frame_buf, s_cam.frame_buf_size,
                               s_cam.jpeg_work_buf, s_cam.jpeg_work_buf_size,
                               &out_size);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "JPEG encode failed: %s", esp_err_to_name(ret));
        xSemaphoreGive(s_cam.capture_mutex);
        return ret;
    }

    // 4. Copy JPEG to caller-owned buffer
    //    (The JPEG encoder already handles cache sync internally —
    //     header in CPU cache + compressed data invalidated from cache.
    //     An extra M2C invalidation here would DISCARD the header.)
    uint8_t *out = malloc(out_size);
    if (!out) {
        xSemaphoreGive(s_cam.capture_mutex);
        return ESP_ERR_NO_MEM;
    }
    memcpy(out, s_cam.jpeg_work_buf, out_size);

    xSemaphoreGive(s_cam.capture_mutex);

    *jpeg_buf  = out;
    *jpeg_size = out_size;
    return ESP_OK;
}

esp_err_t camera_get_motion_capture(const uint8_t **jpeg_buf, uint32_t *jpeg_size)
{
    if (!jpeg_buf || !jpeg_size) return ESP_ERR_INVALID_ARG;

    xSemaphoreTake(s_cam.motion_mutex, portMAX_DELAY);

    if (!s_cam.motion_jpeg || s_cam.motion_jpeg_size == 0) {
        xSemaphoreGive(s_cam.motion_mutex);
        return ESP_ERR_NOT_FOUND;
    }

    *jpeg_buf  = s_cam.motion_jpeg;
    *jpeg_size = s_cam.motion_jpeg_size;

    xSemaphoreGive(s_cam.motion_mutex);
    return ESP_OK;
}

void camera_trigger_motion_capture(void)
{
    if (s_cam.initialized && s_cam.motion_task) {
        xTaskNotifyGive(s_cam.motion_task);
    }
}

bool camera_is_initialized(void)
{
    return s_cam.initialized;
}
