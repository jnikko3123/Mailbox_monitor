/**
 * LD2420 mmWave Presence Sensor Driver Implementation
 */

#include "ld2420.h"
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "LD2420";

#define UART_BUF_SIZE 1024
#define RX_TIMEOUT_MS 1000

typedef struct ld2420_dev_s {
    uart_port_t uart_num;
    ld2420_detection_callback_t callback;
    void *user_data;
    TaskHandle_t task_handle;
    bool running;
    bool detected;
} ld2420_dev_t;

/**
 * UART receive task
 */
static void ld2420_uart_task(void *arg)
{
    ld2420_dev_t *dev = (ld2420_dev_t *)arg;
    uint8_t buffer[UART_BUF_SIZE];
    
    const uint8_t head[] = {0xF4, 0xF3, 0xF2, 0xF1};
    const uint8_t tail[] = {0xF8, 0xF7, 0xF6, 0xF5};

    while (dev->running) {
        int len = uart_read_bytes(dev->uart_num, buffer, UART_BUF_SIZE, pdMS_TO_TICKS(100));
        
        if (len <= 0) {
            continue;
        }

        // Search for frame in buffer
        for (int i = 0; i < len - 12; i++) {
            // Check header
            if (memcmp(&buffer[i], head, 4) == 0) {
                // Potential frame found, check footer (assuming standard report frame size)
                // Standard report is 12 bytes + 4 head + 4 tail = 20 bytes
                // The length byte is at offset 4
                uint16_t data_len = buffer[i+4] | (buffer[i+5] << 8);
                
                if (i + 6 + data_len + 4 <= len) {
                    if (memcmp(&buffer[i + 6 + data_len], tail, 4) == 0) {
                        // Valid frame!
                        // Target state is at buffer[i + 8] for standard presence report
                        // 0x00: None, 0x01: Moving, 0x02: Static, 0x03: Both
                        uint8_t target_state = buffer[i + 8];
                        bool new_detected = (target_state > 0);
                        
                        if (new_detected != dev->detected) {
                            dev->detected = new_detected;
                            if (dev->callback) {
                                dev->callback(new_detected, dev->user_data);
                            }
                        }
                        
                        // Jump past this frame
                        i += 6 + data_len + 3; 
                    }
                }
            }
        }
    }

    vTaskDelete(NULL);
}

ld2420_handle_t ld2420_init(const ld2420_config_t *config)
{
    if (!config) {
        ESP_LOGE(TAG, "Invalid configuration");
        return NULL;
    }

    ld2420_dev_t *dev = calloc(1, sizeof(ld2420_dev_t));
    if (!dev) {
        ESP_LOGE(TAG, "Failed to allocate device structure");
        return NULL;
    }

    dev->uart_num = config->uart_num;
    dev->callback = config->detection_callback;
    dev->user_data = config->user_data;
    dev->running = true;
    dev->detected = false;

    // Configure UART
    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    };

    if (uart_param_config(dev->uart_num, &uart_config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure UART");
        free(dev);
        return NULL;
    }

    if (uart_set_pin(dev->uart_num, config->tx_gpio, config->rx_gpio,
                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set UART pins");
        free(dev);
        return NULL;
    }

    if (uart_driver_install(dev->uart_num, UART_BUF_SIZE * 2, UART_BUF_SIZE * 2,
                           0, NULL, 0) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to install UART driver");
        free(dev);
        return NULL;
    }

    // Create UART task
    if (xTaskCreate(ld2420_uart_task, "ld2420_uart", 4096, dev, 5,
                   &dev->task_handle) != pdPASS) {
        ESP_LOGE(TAG, "Failed to create UART task");
        uart_driver_delete(dev->uart_num);
        free(dev);
        return NULL;
    }

    ESP_LOGI(TAG, "Initialized on UART%d (TX: GPIO%d, RX: GPIO%d)",
             config->uart_num, config->tx_gpio, config->rx_gpio);

    return dev;
}

void ld2420_deinit(ld2420_handle_t handle)
{
    if (!handle) return;

    ld2420_dev_t *dev = (ld2420_dev_t *)handle;
    
    dev->running = false;
    
    // Wait for task to finish
    if (dev->task_handle) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    uart_driver_delete(dev->uart_num);
    free(dev);
}

bool ld2420_is_detected(ld2420_handle_t handle)
{
    if (!handle) return false;
    
    ld2420_dev_t *dev = (ld2420_dev_t *)handle;
    return dev->detected;
}

esp_err_t ld2420_set_sensitivity(ld2420_handle_t handle, uint8_t sensitivity)
{
    if (!handle) return ESP_ERR_INVALID_ARG;
    
    // TODO: Implement LD2420 protocol command to set sensitivity
    ESP_LOGI(TAG, "Set sensitivity to %d%%", sensitivity);
    
    return ESP_OK;
}
