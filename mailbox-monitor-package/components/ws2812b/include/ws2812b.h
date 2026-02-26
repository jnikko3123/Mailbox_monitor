/**
 * WS2812B LED Strip Driver for ESP32-P4
 * 
 * Uses RMT peripheral for precise timing control
 */

#ifndef WS2812B_H
#define WS2812B_H

#include <stdint.h>
#include <stdbool.h>
#include "driver/gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ws2812b_dev_s *ws2812b_handle_t;

/**
 * WS2812B configuration structure
 */
typedef struct {
    gpio_num_t gpio_num;        // GPIO pin for data
    uint16_t led_count;         // Number of LEDs in strip
    uint8_t max_brightness;     // Maximum brightness (0-255)
} ws2812b_config_t;

/**
 * Initialize WS2812B LED strip
 * 
 * @param config Pointer to configuration structure
 * @return Handle to LED strip or NULL on failure
 */
ws2812b_handle_t ws2812b_init(const ws2812b_config_t *config);

/**
 * Deinitialize WS2812B LED strip
 * 
 * @param handle LED strip handle
 */
void ws2812b_deinit(ws2812b_handle_t handle);

/**
 * Set color of a single LED
 * 
 * @param handle LED strip handle
 * @param index LED index (0-based)
 * @param r Red component (0-255)
 * @param g Green component (0-255)
 * @param b Blue component (0-255)
 * @return ESP_OK on success
 */
esp_err_t ws2812b_set_pixel(ws2812b_handle_t handle, uint16_t index, 
                            uint8_t r, uint8_t g, uint8_t b);

/**
 * Set all LEDs to the same color
 * 
 * @param handle LED strip handle
 * @param r Red component (0-255)
 * @param g Green component (0-255)
 * @param b Blue component (0-255)
 * @return ESP_OK on success
 */
esp_err_t ws2812b_set_all(ws2812b_handle_t handle, uint8_t r, uint8_t g, uint8_t b);

/**
 * Clear all LEDs (turn off)
 * 
 * @param handle LED strip handle
 * @return ESP_OK on success
 */
esp_err_t ws2812b_clear(ws2812b_handle_t handle);

/**
 * Refresh LED strip (send updated colors)
 * 
 * @param handle LED strip handle
 * @return ESP_OK on success
 */
esp_err_t ws2812b_refresh(ws2812b_handle_t handle);

/**
 * Set global brightness
 * 
 * @param handle LED strip handle
 * @param brightness Brightness level (0-255)
 * @return ESP_OK on success
 */
esp_err_t ws2812b_set_brightness(ws2812b_handle_t handle, uint8_t brightness);

#ifdef __cplusplus
}
#endif

#endif // WS2812B_H
