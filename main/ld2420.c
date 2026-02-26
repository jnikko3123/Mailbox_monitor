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
    uint8_t *data = malloc(UART_BUF_SIZE);
    
    if (!data) {
        ESP_LOGE(TAG, "Failed to allocate UART buffer");
        vTaskDelete(NULL);
        return;
    }

    while (dev->running) {
        int len = uart_read_bytes(dev->uart_num, data, UART_BUF_SIZE - 1,
                                 pdMS_TO_TICKS(RX_TIMEOUT_MS));
        
        if (len > 0) {
            // Simple detection: if we receive any data, assume detection
            // In a real implementation, parse the LD2420 protocol
            bool new_state = true;
            
            if (new_state != dev->detected) {
                dev->detected = new_state;
                if (dev->callback) {
                    dev->callback(new_state, dev->user_data);
                }
            }
        } else {
            // No data = no detection
            if (dev->detected) {
                dev->detected = false;
                if (dev->callback) {
                    dev->callback(false, dev->user_data);
                }
            }
        }
    }

    free(data);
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
