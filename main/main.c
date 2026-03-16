/**
 * ESP32-P4 Mailbox Monitor
 * 
 * Features:
 * - Door sensor monitoring (reed switch)
 * - LD2420 mmWave sensor for mail detection
 * - WS2812B LED status indication
 * - Ethernet connectivity
 * - HTTP server for status and control
 * - Home Assistant webhook integration
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_http_client.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "esp_mac.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"

#include "ws2812b.h"
#include "ld2420.h"
#include "camera.h"

static const char *TAG = "MAILBOX";

// Hardware Configuration (Waveshare ESP32-P4-ETH exposed header pins)
#define DOOR_SENSOR_GPIO    GPIO_NUM_4
#define LED_DATA_GPIO       GPIO_NUM_2
#define NUM_LEDS            30
#define LD2420_UART_NUM     UART_NUM_1
#define LD2420_TX_GPIO      GPIO_NUM_5
#define LD2420_RX_GPIO      GPIO_NUM_6

// Camera SCCB I2C GPIO (ESP32-P4 MIPI CSI standard pins)
#define CAM_SCCB_SCL_GPIO   8
#define CAM_SCCB_SDA_GPIO   7
#define CAM_RESET_GPIO      (-1)  // -1 = not connected
#define CAM_PWDN_GPIO       (-1)  // -1 = not connected
#define CAM_H_RES           640
#define CAM_V_RES           480
#define CAM_JPEG_QUALITY    80

// Ethernet Configuration (Waveshare ESP32-P4-ETH with IP101 PHY)
#define ETH_PHY_ADDR        1
#define ETH_MDC_GPIO        GPIO_NUM_31
#define ETH_MDIO_GPIO       GPIO_NUM_52
#define ETH_PHY_POWER_GPIO  GPIO_NUM_51

// Home Assistant Configuration
#define HA_WEBHOOK_URL      "http://172.16.100.20:8123/api/webhook/mailbox_event"
#define HA_API_TOKEN        "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9.eyJpc3MiOiJhMTYxYjQ0MmJmZTA0NDE0YTFjZDFiOGRkYzA3ODk2YiIsImlhdCI6MTc3MjA4Njg5MiwiZXhwIjoyMDg3NDQ2ODkyfQ.dTYnOVmhnGLUGeIoZGafFVIvXLgHSYu-nnDn_ZfcDx8"

// System State
typedef struct {
    bool door_open;
    bool mail_detected;
    bool led_enabled;
    uint32_t mail_count;
    char ip_address[16];
    char ha_webhook_url[128];
    char ha_api_token[256];
} mailbox_state_t;

static mailbox_state_t g_state = {
    .door_open = false,
    .mail_detected = false,
    .led_enabled = true,
    .mail_count = 0,
    .ip_address = "0.0.0.0",
    .ha_webhook_url = HA_WEBHOOK_URL,
    .ha_api_token = HA_API_TOKEN
};

// Mutex for g_state
static SemaphoreHandle_t g_state_mutex = NULL;

// Queue for door sensor events
static QueueHandle_t g_door_evt_queue = NULL;

// HTTP Server Handle
static httpd_handle_t g_server = NULL;

// WS2812B Handle
static ws2812b_handle_t g_led_strip = NULL;

// LD2420 Handle  
static ld2420_handle_t g_mmwave = NULL;

/**
 * Update LED strip based on system state
 */
static void update_led_status(void)
{
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    bool led_enabled = g_state.led_enabled;
    bool door_open = g_state.door_open;
    bool mail_detected = g_state.mail_detected;
    xSemaphoreGive(g_state_mutex);

    if (!led_enabled || !g_led_strip) {
        return;
    }

    if (door_open) {
        // Door open: White illumination
        ws2812b_set_all(g_led_strip, 255, 255, 255);
    } else if (mail_detected) {
        // Mail detected: Green pulse
        static int16_t brightness = 0;
        static int8_t direction = 5;
        brightness += direction;
        if (brightness >= 255) {
            brightness = 255;
            direction = -direction;
        } else if (brightness <= 0) {
            brightness = 0;
            direction = -direction;
        }
        ws2812b_set_all(g_led_strip, 0, brightness, 0);
    } else {
        // Normal: Dim blue
        ws2812b_set_all(g_led_strip, 0, 0, 30);
    }
    
    ws2812b_refresh(g_led_strip);
}

/**
 * HTTP client event handler
 */
static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    switch (evt->event_id) {
    case HTTP_EVENT_ERROR:
        ESP_LOGW(TAG, "HTTP client error");
        break;
    case HTTP_EVENT_ON_CONNECTED:
        ESP_LOGD(TAG, "HTTP client connected");
        break;
    case HTTP_EVENT_HEADERS_SENT:
        ESP_LOGD(TAG, "HTTP headers sent");
        break;
    case HTTP_EVENT_ON_FINISH:
        ESP_LOGD(TAG, "HTTP request finished");
        break;
    case HTTP_EVENT_DISCONNECTED:
        ESP_LOGD(TAG, "HTTP client disconnected");
        break;
    default:
        break;
    }
    return ESP_OK;
}

/**
 * Load configuration from NVS
 */
static void load_config_from_nvs(void)
{
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READONLY, &my_handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "No NVS config found, using defaults");
        return;
    }

    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    size_t required_size;
    
    if (nvs_get_str(my_handle, "ha_url", NULL, &required_size) == ESP_OK && required_size <= sizeof(g_state.ha_webhook_url)) {
        nvs_get_str(my_handle, "ha_url", g_state.ha_webhook_url, &required_size);
    }
    
    if (nvs_get_str(my_handle, "ha_token", NULL, &required_size) == ESP_OK && required_size <= sizeof(g_state.ha_api_token)) {
        nvs_get_str(my_handle, "ha_token", g_state.ha_api_token, &required_size);
    }
    xSemaphoreGive(g_state_mutex);

    nvs_close(my_handle);
    ESP_LOGI(TAG, "Config loaded from NVS");
}

/**
 * Save configuration to NVS
 */
static esp_err_t save_config_to_nvs(const char *url, const char *token)
{
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &my_handle);
    if (err != ESP_OK) return err;

    if (url) nvs_set_str(my_handle, "ha_url", url);
    if (token) nvs_set_str(my_handle, "ha_token", token);
    
    err = nvs_commit(my_handle);
    nvs_close(my_handle);
    return err;
}

/**
 * Send webhook notification to Home Assistant
 */
static void send_ha_webhook(const char *event_type, const char *data)
{
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    char url[128];
    char token[256];
    char ip[16];
    uint32_t count = g_state.mail_count;
    strlcpy(url, g_state.ha_webhook_url, sizeof(url));
    strlcpy(token, g_state.ha_api_token, sizeof(token));
    strlcpy(ip, g_state.ip_address, sizeof(ip));
    xSemaphoreGive(g_state_mutex);

    // Don't send if we don't have an IP yet
    if (strcmp(ip, "0.0.0.0") == 0) {
        ESP_LOGW(TAG, "No IP address, skipping webhook");
        return;
    }

    char post_data[256];
    snprintf(post_data, sizeof(post_data),
        "{\"event\":\"%s\",\"data\":\"%s\",\"mail_count\":%lu}",
        event_type, data, count);

    esp_http_client_config_t config = {
        .url = url,
        .event_handler = http_event_handler,
        .timeout_ms = 5000,
        .method = HTTP_METHOD_POST,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        ESP_LOGE(TAG, "Failed to create HTTP client");
        return;
    }

    // Set headers
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Authorization", "Bearer ");
    char auth_hdr[300];
    snprintf(auth_hdr, sizeof(auth_hdr), "Bearer %s", token);
    esp_http_client_set_header(client, "Authorization", auth_hdr);
    esp_http_client_set_post_field(client, post_data, strlen(post_data));

    // Perform request
    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        int status = esp_http_client_get_status_code(client);
        ESP_LOGI(TAG, "Webhook sent: %s (HTTP %d)", event_type, status);
    } else {
        ESP_LOGE(TAG, "Webhook failed: %s (%s)", event_type, esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
}

/**
 * Door sensor interrupt handler
 */
static void IRAM_ATTR door_sensor_isr_handler(void *arg)
{
    uint32_t gpio_num = (uint32_t)arg;
    xQueueSendFromISR(g_door_evt_queue, &gpio_num, NULL);
}

/**
 * Door sensor monitoring task
 */
static void door_sensor_task(void *pvParameters)
{
    uint32_t io_num;
    bool last_state = gpio_get_level(DOOR_SENSOR_GPIO);
    
    while (1) {
        if (xQueueReceive(g_door_evt_queue, &io_num, portMAX_DELAY)) {
            // Debounce delay
            vTaskDelay(pdMS_TO_TICKS(50));
            bool current_state = gpio_get_level(DOOR_SENSOR_GPIO);
            
            if (current_state != last_state) {
                xSemaphoreTake(g_state_mutex, portMAX_DELAY);
                g_state.door_open = current_state;
                xSemaphoreGive(g_state_mutex);

                ESP_LOGI(TAG, "Door %s", current_state ? "OPENED" : "CLOSED");
                
                if (current_state) {
                    send_ha_webhook("door_opened", "");
                } else {
                    send_ha_webhook("door_closed", "");
                    // Reset mail detection when door closes
                    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
                    g_state.mail_detected = false;
                    xSemaphoreGive(g_state_mutex);
                }
                
                last_state = current_state;
                update_led_status();
            }
        }
    }
}

/**
 * LD2420 mmWave sensor callback
 */
static void ld2420_detection_callback(bool detected, void *user_data)
{
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    bool door_open = g_state.door_open;
    bool already_detected = g_state.mail_detected;
    
    if (detected && !door_open && !already_detected) {
        g_state.mail_detected = true;
        g_state.mail_count++;
        uint32_t count = g_state.mail_count;
        xSemaphoreGive(g_state_mutex);

        ESP_LOGI(TAG, "Mail detected! Count: %lu", count);
        camera_trigger_motion_capture();
        send_ha_webhook("mail_detected", "");
        update_led_status();
    } else {
        xSemaphoreGive(g_state_mutex);
    }
}

/**
 * HTTP GET /status endpoint
 */
static esp_err_t status_get_handler(httpd_req_t *req)
{
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    mailbox_state_t snapshot = g_state;
    xSemaphoreGive(g_state_mutex);

    char response[512];
    snprintf(response, sizeof(response),
        "{\n"
        "  \"door_open\": %s,\n"
        "  \"mail_detected\": %s,\n"
        "  \"mail_count\": %lu,\n"
        "  \"led_enabled\": %s,\n"
        "  \"camera_enabled\": %s,\n"
        "  \"ip_address\": \"%s\"\n"
        "}",
        snapshot.door_open ? "true" : "false",
        snapshot.mail_detected ? "true" : "false",
        snapshot.mail_count,
        snapshot.led_enabled ? "true" : "false",
        camera_is_initialized() ? "true" : "false",
        snapshot.ip_address
    );
    
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, response, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/**
 * HTTP POST /led endpoint
 */
static esp_err_t led_post_handler(httpd_req_t *req)
{
    char buf[100];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    buf[ret] = '\0';
    
    // Simple parsing: "on" or "off"
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    if (strstr(buf, "on")) {
        g_state.led_enabled = true;
    } else if (strstr(buf, "off")) {
        g_state.led_enabled = false;
        if (g_led_strip) {
            ws2812b_clear(g_led_strip);
        }
    }
    xSemaphoreGive(g_state_mutex);
    
    httpd_resp_send(req, "OK", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/**
 * HTTP GET /stream endpoint — MJPEG stream
 */
static esp_err_t stream_get_handler(httpd_req_t *req)
{
    if (!camera_is_initialized()) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,
                           "Camera not initialised");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "multipart/x-mixed-replace;boundary=frame");
    char hdr[128];

    while (1) {
        uint8_t *jpeg_buf = NULL;
        uint32_t jpeg_size = 0;

        esp_err_t ret = camera_capture_jpeg(&jpeg_buf, &jpeg_size);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Stream capture failed: %s", esp_err_to_name(ret));
            break;
        }

        int hdr_len = snprintf(hdr, sizeof(hdr),
            "\r\n--frame\r\n"
            "Content-Type: image/jpeg\r\n"
            "Content-Length: %lu\r\n\r\n",
            (unsigned long)jpeg_size);

        if (httpd_resp_send_chunk(req, hdr, hdr_len) != ESP_OK ||
            httpd_resp_send_chunk(req, (char *)jpeg_buf, jpeg_size) != ESP_OK) {
            free(jpeg_buf);
            break;
        }
        free(jpeg_buf);
    }
    return ESP_OK;
}

/**
 * HTTP GET /capture endpoint — single JPEG snapshot
 */
static esp_err_t capture_get_handler(httpd_req_t *req)
{
    if (!camera_is_initialized()) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,
                           "Camera not initialised");
        return ESP_FAIL;
    }

    uint8_t *jpeg_buf = NULL;
    uint32_t jpeg_size = 0;
    esp_err_t ret = camera_capture_jpeg(&jpeg_buf, &jpeg_size);
    if (ret != ESP_OK) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Content-Disposition",
                       "inline; filename=capture.jpg");
    httpd_resp_send(req, (char *)jpeg_buf, jpeg_size);
    free(jpeg_buf);
    return ESP_OK;
}

/**
 * HTTP GET /capture/motion endpoint — last motion-triggered JPEG
 */
static esp_err_t motion_capture_get_handler(httpd_req_t *req)
{
    const uint8_t *jpeg_buf = NULL;
    uint32_t jpeg_size = 0;

    if (camera_get_motion_capture(&jpeg_buf, &jpeg_size) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND,
                           "No motion capture available yet");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Content-Disposition",
                       "inline; filename=motion.jpg");
    httpd_resp_send(req, (char *)jpeg_buf, jpeg_size);
    return ESP_OK;
}

/**
 * HTTP POST /config endpoint
 * Body: ha_url=...&ha_token=...
 */
static esp_err_t config_post_handler(httpd_req_t *req)
{
    char buf[512];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret <= 0) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    buf[ret] = '\0';

    char url[128] = {0};
    char token[256] = {0};

    // Simple manual query param parsing
    char *p_url = strstr(buf, "ha_url=");
    char *p_token = strstr(buf, "ha_token=");

    if (p_url) {
        p_url += 7;
        char *end = strchr(p_url, '&');
        if (end) *end = '\0';
        strlcpy(url, p_url, sizeof(url));
        if (end) *end = '&';
    }

    if (p_token) {
        p_token += 9;
        char *end = strchr(p_token, '&');
        if (end) *end = '\0';
        strlcpy(token, p_token, sizeof(token));
        if (end) *end = '&';
    }

    if (strlen(url) > 0 || strlen(token) > 0) {
        xSemaphoreTake(g_state_mutex, portMAX_DELAY);
        if (strlen(url) > 0) strlcpy(g_state.ha_webhook_url, url, sizeof(g_state.ha_webhook_url));
        if (strlen(token) > 0) strlcpy(g_state.ha_api_token, token, sizeof(g_state.ha_api_token));
        xSemaphoreGive(g_state_mutex);
        
        save_config_to_nvs(strlen(url) > 0 ? url : NULL, 
                           strlen(token) > 0 ? token : NULL);
        
        ESP_LOGI(TAG, "Config updated via HTTP");
        httpd_resp_send(req, "Config Updated and Saved to NVS", HTTPD_RESP_USE_STRLEN);
    } else {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid parameters");
    }

    return ESP_OK;
}

/**
 * HTTP POST /reset endpoint
 */
static esp_err_t reset_post_handler(httpd_req_t *req)
{
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    g_state.mail_detected = false;
    g_state.mail_count = 0;
    xSemaphoreGive(g_state_mutex);

    ESP_LOGI(TAG, "System reset");
    update_led_status();
    
    httpd_resp_send(req, "OK", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/**
 * Start HTTP server
 */
static void start_webserver(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;
    config.max_uri_handlers = 16;
    config.stack_size = 16384;          // Camera capture needs extra stack
    config.send_wait_timeout = 30;      // Generous for MJPEG streaming
    config.recv_wait_timeout = 30;
    
    ESP_LOGI(TAG, "Starting HTTP server");
    
    if (httpd_start(&g_server, &config) == ESP_OK) {
        // Register handlers
        httpd_uri_t status_uri = {
            .uri = "/status",
            .method = HTTP_GET,
            .handler = status_get_handler
        };
        httpd_register_uri_handler(g_server, &status_uri);
        
        httpd_uri_t led_uri = {
            .uri = "/led",
            .method = HTTP_POST,
            .handler = led_post_handler
        };
        httpd_register_uri_handler(g_server, &led_uri);
        
        httpd_uri_t reset_uri = {
            .uri = "/reset",
            .method = HTTP_POST,
            .handler = reset_post_handler
        };
        httpd_register_uri_handler(g_server, &reset_uri);

        httpd_uri_t stream_uri = {
            .uri = "/stream",
            .method = HTTP_GET,
            .handler = stream_get_handler
        };
        httpd_register_uri_handler(g_server, &stream_uri);

        httpd_uri_t capture_uri = {
            .uri = "/capture",
            .method = HTTP_GET,
            .handler = capture_get_handler
        };
        httpd_register_uri_handler(g_server, &capture_uri);

        httpd_uri_t motion_uri = {
            .uri = "/capture/motion",
            .method = HTTP_GET,
            .handler = motion_capture_get_handler
        };
        httpd_register_uri_handler(g_server, &motion_uri);

        httpd_uri_t config_uri = {
            .uri = "/config",
            .method = HTTP_POST,
            .handler = config_post_handler
        };
        httpd_register_uri_handler(g_server, &config_uri);

        ESP_LOGI(TAG, "HTTP server started");
    } else {
        ESP_LOGE(TAG, "Failed to start HTTP server");
    }
}

/**
 * Ethernet event handler
 */
static void eth_event_handler(void *arg, esp_event_base_t event_base,
                              int32_t event_id, void *event_data)
{
    uint8_t mac_addr[6] = {0};
    esp_eth_handle_t eth_handle = *(esp_eth_handle_t *)event_data;

    switch (event_id) {
    case ETHERNET_EVENT_CONNECTED:
        esp_eth_ioctl(eth_handle, ETH_CMD_G_MAC_ADDR, mac_addr);
        ESP_LOGI(TAG, "Ethernet Link Up");
        ESP_LOGI(TAG, "Ethernet HW Addr %02x:%02x:%02x:%02x:%02x:%02x",
                 mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
        break;
    case ETHERNET_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "Ethernet Link Down");
        break;
    case ETHERNET_EVENT_START:
        ESP_LOGI(TAG, "Ethernet Started");
        break;
    case ETHERNET_EVENT_STOP:
        ESP_LOGI(TAG, "Ethernet Stopped");
        break;
    default:
        break;
    }
}

/**
 * IP event handler
 */
static void ip_event_handler(void *arg, esp_event_base_t event_base,
                             int32_t event_id, void *event_data)
{
    ip_event_got_ip_t *event = (ip_event_got_ip_t *) event_data;
    const esp_netif_ip_info_t *ip_info = &event->ip_info;

    ESP_LOGI(TAG, "Ethernet Got IP Address");
    ESP_LOGI(TAG, "IP          : " IPSTR, IP2STR(&ip_info->ip));
    ESP_LOGI(TAG, "Netmask     : " IPSTR, IP2STR(&ip_info->netmask));
    ESP_LOGI(TAG, "Gateway     : " IPSTR, IP2STR(&ip_info->gw));
    
    xSemaphoreTake(g_state_mutex, portMAX_DELAY);
    snprintf(g_state.ip_address, sizeof(g_state.ip_address), 
             IPSTR, IP2STR(&ip_info->ip));
    xSemaphoreGive(g_state_mutex);
    
    // Start web server once we have IP
    start_webserver();
}

/**
 * Initialize Ethernet
 */
static esp_err_t init_ethernet(void)
{
    esp_err_t ret;

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    esp_netif_config_t cfg = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *eth_netif = esp_netif_new(&cfg);
    if (!eth_netif) {
        ESP_LOGE(TAG, "Failed to create Ethernet netif");
        return ESP_FAIL;
    }
    
    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.phy_addr = ETH_PHY_ADDR;
    phy_config.reset_gpio_num = ETH_PHY_POWER_GPIO;
    
    eth_esp32_emac_config_t esp32_emac_config = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    esp32_emac_config.smi_gpio.mdc_num = ETH_MDC_GPIO;
    esp32_emac_config.smi_gpio.mdio_num = ETH_MDIO_GPIO;
    
    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&esp32_emac_config, &mac_config);
    esp_eth_phy_t *phy = esp_eth_phy_new_ip101(&phy_config);
    if (!mac || !phy) {
        ESP_LOGE(TAG, "Failed to create Ethernet MAC/PHY");
        return ESP_FAIL;
    }
    
    esp_eth_config_t config = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t eth_handle = NULL;

    ret = esp_eth_driver_install(&config, &eth_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to install Ethernet driver: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ret = esp_netif_attach(eth_netif, esp_eth_new_netif_glue(eth_handle));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to attach netif: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ret = esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, &eth_event_handler, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register ETH event handler: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, &ip_event_handler, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register IP event handler: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ret = esp_eth_start(eth_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start Ethernet: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "Ethernet initialized");
    return ESP_OK;
}

/**
 * Initialize door sensor GPIO
 */
static void init_door_sensor(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << DOOR_SENSOR_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_ANYEDGE
    };
    gpio_config(&io_conf);
    
    // Create queue for door sensor events
    g_door_evt_queue = xQueueCreate(10, sizeof(uint32_t));
    
    // Install gpio isr service
    gpio_install_isr_service(0);
    // Hook isr handler for specific gpio pin
    gpio_isr_handler_add(DOOR_SENSOR_GPIO, door_sensor_isr_handler, (void*) DOOR_SENSOR_GPIO);
    
    ESP_LOGI(TAG, "Door sensor initialized on GPIO%d (Interrupt driven)", DOOR_SENSOR_GPIO);
}

/**
 * Main application entry point
 */
void app_main(void)
{
    ESP_LOGI(TAG, "ESP32-P4 Mailbox Monitor Starting...");
    
    // Initialize mutexes
    g_state_mutex = xSemaphoreCreateMutex();
    if (g_state_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create state mutex");
        return;
    }
    
    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Load configuration
    load_config_from_nvs();
    
    // Initialize Ethernet (non-fatal — board continues without network if this fails)
    esp_err_t eth_ret = init_ethernet();
    if (eth_ret != ESP_OK) {
        ESP_LOGW(TAG, "Ethernet init failed (%s), continuing without network", esp_err_to_name(eth_ret));
    }
    
    // Initialize door sensor
    init_door_sensor();
    
    // Initialize WS2812B LED strip
    ws2812b_config_t led_config = {
        .gpio_num = LED_DATA_GPIO,
        .led_count = NUM_LEDS,
        .max_brightness = 255
    };
    g_led_strip = ws2812b_init(&led_config);
    if (g_led_strip) {
        ESP_LOGI(TAG, "LED strip initialized");
        ws2812b_clear(g_led_strip);
    } else {
        ESP_LOGE(TAG, "Failed to initialize LED strip");
    }
    
    // Initialize LD2420 mmWave sensor
    ld2420_config_t mmwave_config = {
        .uart_num = LD2420_UART_NUM,
        .tx_gpio = LD2420_TX_GPIO,
        .rx_gpio = LD2420_RX_GPIO,
        .detection_callback = ld2420_detection_callback,
        .user_data = NULL
    };
    g_mmwave = ld2420_init(&mmwave_config);
    if (g_mmwave) {
        ESP_LOGI(TAG, "LD2420 sensor initialized");
    } else {
        ESP_LOGE(TAG, "Failed to initialize LD2420 sensor");
    }
    
    // Initialize camera (non-fatal — system works without camera)
    camera_config_t cam_cfg = {
        .sccb_scl_gpio = CAM_SCCB_SCL_GPIO,
        .sccb_sda_gpio = CAM_SCCB_SDA_GPIO,
        .reset_gpio    = CAM_RESET_GPIO,
        .pwdn_gpio     = CAM_PWDN_GPIO,
        .h_res         = CAM_H_RES,
        .v_res         = CAM_V_RES,
        .jpeg_quality  = CAM_JPEG_QUALITY,
    };
    esp_err_t cam_ret = camera_init(&cam_cfg);
    if (cam_ret != ESP_OK) {
        ESP_LOGW(TAG, "Camera init failed (%s), continuing without camera",
                 esp_err_to_name(cam_ret));
    }

    // Start door sensor task
    xTaskCreate(door_sensor_task, "door_sensor", 4096, NULL, 5, NULL);
    
    ESP_LOGI(TAG, "System initialized successfully");
    
    // Main loop - LED updates
    while (1) {
        update_led_status();
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
