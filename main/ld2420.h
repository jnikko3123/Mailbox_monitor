/**
 * LD2420 mmWave Presence Sensor Driver for ESP32-P4
 * 
 * 24GHz radar sensor for detecting moving objects
 */

#ifndef LD2420_H
#define LD2420_H

#include <stdint.h>
#include <stdbool.h>
#include "driver/uart.h"
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ld2420_dev_s *ld2420_handle_t;

/**
 * Detection callback function type
 * 
 * @param detected True if object detected, false otherwise
 * @param user_data User data passed during initialization
 */
typedef void (*ld2420_detection_callback_t)(bool detected, void *user_data);

/**
 * LD2420 configuration structure
 */
typedef struct {
    uart_port_t uart_num;                           // UART port number
    gpio_num_t tx_gpio;                             // TX GPIO
    gpio_num_t rx_gpio;                             // RX GPIO
    ld2420_detection_callback_t detection_callback; // Detection callback
    void *user_data;                                // User data for callback
} ld2420_config_t;

/**
 * Initialize LD2420 sensor
 * 
 * @param config Pointer to configuration structure
 * @return Handle to sensor or NULL on failure
 */
ld2420_handle_t ld2420_init(const ld2420_config_t *config);

/**
 * Deinitialize LD2420 sensor
 * 
 * @param handle Sensor handle
 */
void ld2420_deinit(ld2420_handle_t handle);

/**
 * Check if motion is currently detected
 * 
 * @param handle Sensor handle
 * @return true if motion detected, false otherwise
 */
bool ld2420_is_detected(ld2420_handle_t handle);

/**
 * Set detection sensitivity
 * 
 * @param handle Sensor handle
 * @param sensitivity Sensitivity level (0-100)
 * @return ESP_OK on success
 */
esp_err_t ld2420_set_sensitivity(ld2420_handle_t handle, uint8_t sensitivity);

#ifdef __cplusplus
}
#endif

#endif // LD2420_H
