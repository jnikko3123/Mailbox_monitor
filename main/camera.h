/**
 * OV5640 MIPI CSI Camera Driver for ESP32-P4
 *
 * Pipeline: OV5640 → MIPI CSI → ISP (RAW8→RGB565) → HW JPEG Encoder
 * Provides MJPEG streaming and single-frame capture.
 */

#ifndef CAMERA_H
#define CAMERA_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Camera configuration
 *
 * GPIO pins for SCCB I2C must match your board's MIPI CSI connector.
 * Verify against your board schematic if sensor detection fails.
 */
typedef struct {
    int sccb_scl_gpio;      // SCCB I2C clock GPIO
    int sccb_sda_gpio;      // SCCB I2C data GPIO
    int reset_gpio;         // Camera reset GPIO (-1 if not connected)
    int pwdn_gpio;          // Camera power-down GPIO (-1 if not connected)
    int h_res;              // Horizontal resolution (e.g. 640)
    int v_res;              // Vertical resolution (e.g. 480)
    int jpeg_quality;       // JPEG quality (1-100, higher = better)
} camera_config_t;

/**
 * Initialize the camera subsystem (LDO, sensor, ISP, CSI, JPEG encoder)
 *
 * @param config Camera configuration
 * @return ESP_OK on success
 */
esp_err_t camera_init(const camera_config_t *config);

/**
 * Capture a single JPEG frame (synchronous, blocks until frame ready)
 *
 * @param[out] jpeg_buf  Pointer set to JPEG data — caller must free() this
 * @param[out] jpeg_size Size of JPEG data in bytes
 * @return ESP_OK on success
 */
esp_err_t camera_capture_jpeg(uint8_t **jpeg_buf, uint32_t *jpeg_size);

/**
 * Get the latest motion-triggered capture
 *
 * @param[out] jpeg_buf  Pointer to internal JPEG buffer (do NOT free)
 * @param[out] jpeg_size Size of JPEG data in bytes
 * @return ESP_OK if available, ESP_ERR_NOT_FOUND if no capture yet
 */
esp_err_t camera_get_motion_capture(const uint8_t **jpeg_buf, uint32_t *jpeg_size);

/**
 * Trigger an asynchronous motion capture (safe from any task context)
 */
void camera_trigger_motion_capture(void);

/**
 * Check if camera is initialized and operational
 */
bool camera_is_initialized(void);

#ifdef __cplusplus
}
#endif

#endif // CAMERA_H
