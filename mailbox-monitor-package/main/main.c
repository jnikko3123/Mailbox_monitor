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
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "esp_mac.h"

#include "ws2812b.h"
#include "ld2420.h"

static const char *TAG = "MAILBOX";

// Hardware Configuration
#define DOOR_SENSOR_GPIO    GPIO_NUM_1
#define LED_DATA_GPIO       GPIO_NUM_2
#define NUM_LEDS            30
#define LD2420_UART_NUM     UART_NUM_1
#define LD2420_TX_GPIO      GPIO_NUM_8
#define LD2420_RX_GPIO      GPIO_NUM_9

// Ethernet Configuration
#define ETH_PHY_ADDR        1
#define ETH_MDC_GPIO        GPIO_NUM_51
#define ETH_MDIO_GPIO       GPIO_NUM_52
#define ETH_RESET_GPIO      GPIO_NUM_NC

// Home Assistant Configuration
#define HA_WEBHOOK_URL      "http://YOUR_HA_IP:8123/api/webhook/mailbox_event"
#define HA_API_TOKEN        "YOUR_LONG_LIVED_ACCESS_TOKEN"

// System State
typedef struct {
    bool door_open;
    bool mail_detected;
    bool led_enabled;
    uint32_t mail_count;
    char ip_address[16];
} mailbox_state_t;

static mailbox_state_t g_state = {
    .door_open = false,
    .mail_detected = false,
    .led_enabled = true,
    .mail_count = 0,
    .ip_address = "0.0.0.0"
};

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
    if (!g_state.led_enabled || !g_led_strip) {
        return;
    }

    if (g_state.door_open) {
        // Door open: White illumination
        ws2812b_set_all(g_led_strip, 255, 255, 255);
    } else if (g_state.mail_detected) {
        // Mail detected: Green pulse
        static uint8_t brightness = 0;
        static int8_t direction = 5;
        brightness += direction;
        if (brightness >= 255 || brightness <= 0) {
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
 * Send webhook notification to Home Assistant
 */
static void send_ha_webhook(const char *event_type, const char *data)
{
    // TODO: Implement HTTP client to send webhook
    // This requires esp_http_client component
    ESP_LOGI(TAG, "Webhook: %s - %s", event_type, data);
}

/**
 * Door sensor interrupt handler
 */
static void IRAM_ATTR door_sensor_isr(void *arg)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    // Signal task to handle door state change
    // (Implement with task notification or queue)
}

/**
 * Door sensor monitoring task
 */
static void door_sensor_task(void *pvParameters)
{
    bool last_state = false;
    
    while (1) {
        bool current_state = gpio_get_level(DOOR_SENSOR_GPIO);
        
        if (current_state != last_state) {
            g_state.door_open = current_state;
            ESP_LOGI(TAG, "Door %s", current_state ? "OPENED" : "CLOSED");
            
            if (current_state) {
                send_ha_webhook("door_opened", "");
            } else {
                send_ha_webhook("door_closed", "");
                // Reset mail detection when door closes
                g_state.mail_detected = false;
            }
            
            last_state = current_state;
            update_led_status();
        }
        
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

/**
 * LD2420 mmWave sensor callback
 */
static void ld2420_detection_callback(bool detected, void *user_data)
{
    if (detected && !g_state.door_open && !g_state.mail_detected) {
        g_state.mail_detected = true;
        g_state.mail_count++;
        ESP_LOGI(TAG, "Mail detected! Count: %lu", g_state.mail_count);
        send_ha_webhook("mail_detected", "");
        update_led_status();
    }
}

/**
 * HTTP GET /status endpoint
 */
static esp_err_t status_get_handler(httpd_req_t *req)
{
    char response[256];
    snprintf(response, sizeof(response),
        "{\n"
        "  \"door_open\": %s,\n"
        "  \"mail_detected\": %s,\n"
        "  \"mail_count\": %lu,\n"
        "  \"led_enabled\": %s,\n"
        "  \"ip_address\": \"%s\"\n"
        "}",
        g_state.door_open ? "true" : "false",
        g_state.mail_detected ? "true" : "false",
        g_state.mail_count,
        g_state.led_enabled ? "true" : "false",
        g_state.ip_address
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
    if (strstr(buf, "on")) {
        g_state.led_enabled = true;
    } else if (strstr(buf, "off")) {
        g_state.led_enabled = false;
        if (g_led_strip) {
            ws2812b_clear(g_led_strip);
        }
    }
    
    httpd_resp_send(req, "OK", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/**
 * HTTP POST /reset endpoint
 */
static esp_err_t reset_post_handler(httpd_req_t *req)
{
    g_state.mail_detected = false;
    g_state.mail_count = 0;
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
    
    snprintf(g_state.ip_address, sizeof(g_state.ip_address), 
             IPSTR, IP2STR(&ip_info->ip));
    
    // Start web server once we have IP
    start_webserver();
}

/**
 * Initialize Ethernet
 */
static void init_ethernet(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    
    esp_netif_config_t cfg = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *eth_netif = esp_netif_new(&cfg);
    
    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.phy_addr = ETH_PHY_ADDR;
    phy_config.reset_gpio_num = ETH_RESET_GPIO;
    
    eth_esp32_emac_config_t esp32_emac_config = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    esp32_emac_config.smi_mdc_gpio_num = ETH_MDC_GPIO;
    esp32_emac_config.smi_mdio_gpio_num = ETH_MDIO_GPIO;
    
    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&esp32_emac_config, &mac_config);
    esp_eth_phy_t *phy = esp_eth_phy_new_lan87xx(&phy_config);
    
    esp_eth_config_t config = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t eth_handle = NULL;
    ESP_ERROR_CHECK(esp_eth_driver_install(&config, &eth_handle));
    
    ESP_ERROR_CHECK(esp_netif_attach(eth_netif, esp_eth_new_netif_glue(eth_handle)));
    
    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, &eth_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, &ip_event_handler, NULL));
    
    ESP_ERROR_CHECK(esp_eth_start(eth_handle));
    
    ESP_LOGI(TAG, "Ethernet initialized");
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
    
    ESP_LOGI(TAG, "Door sensor initialized on GPIO%d", DOOR_SENSOR_GPIO);
}

/**
 * Main application entry point
 */
void app_main(void)
{
    ESP_LOGI(TAG, "ESP32-P4 Mailbox Monitor Starting...");
    
    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    // Initialize Ethernet
    init_ethernet();
    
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
    
    // Start door sensor task
    xTaskCreate(door_sensor_task, "door_sensor", 4096, NULL, 5, NULL);
    
    ESP_LOGI(TAG, "System initialized successfully");
    
    // Main loop - LED updates
    while (1) {
        update_led_status();
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
