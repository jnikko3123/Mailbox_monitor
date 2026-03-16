/**
 * WS2812B LED Strip Driver Implementation
 * 
 * Fixed integer overflow warnings by using uint64_t for timing calculations
 */

#include "ws2812b.h"
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"

static const char *TAG = "WS2812B";

// WS2812B timing specifications (in nanoseconds)
#define T0H_NS  400   // 0 bit high time
#define T0L_NS  850   // 0 bit low time
#define T1H_NS  800   // 1 bit high time
#define T1L_NS  450   // 1 bit low time
#define RESET_US 50   // Reset time in microseconds

// RMT resolution
#define RMT_RESOLUTION_HZ 10000000  // 10MHz (100ns tick)

// Timing conversion macros with uint64_t to prevent overflow
#define NS_TO_RMT_TICKS(ns)  ((uint64_t)(ns) * RMT_RESOLUTION_HZ / 1000000000)
#define US_TO_RMT_TICKS(us)  ((uint64_t)(us) * RMT_RESOLUTION_HZ / 1000000)

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} ws2812b_pixel_t;

typedef struct ws2812b_dev_s {
    rmt_channel_handle_t channel;
    rmt_encoder_handle_t encoder;
    ws2812b_pixel_t *pixels;
    uint8_t *grb_buffer;
    uint16_t led_count;
    uint8_t brightness;
    gpio_num_t gpio_num;
} ws2812b_dev_t;

/**
 * Custom RMT encoder for WS2812B protocol
 */
typedef struct {
    rmt_encoder_t base;
    rmt_encoder_t *bytes_encoder;
    rmt_encoder_t *copy_encoder;
    int state;
    rmt_symbol_word_t reset_code;
} rmt_ws2812b_encoder_t;

static size_t rmt_encode_ws2812b(rmt_encoder_t *encoder, rmt_channel_handle_t channel,
                                 const void *primary_data, size_t data_size,
                                 rmt_encode_state_t *ret_state)
{
    rmt_ws2812b_encoder_t *ws2812b_encoder = __containerof(encoder, rmt_ws2812b_encoder_t, base);
    rmt_encode_state_t session_state = RMT_ENCODING_RESET;
    size_t encoded_symbols = 0;

    switch (ws2812b_encoder->state) {
    case 0: // Send RGB data
        encoded_symbols += ws2812b_encoder->bytes_encoder->encode(
            ws2812b_encoder->bytes_encoder, channel, primary_data, data_size, &session_state);
        if (session_state & RMT_ENCODING_COMPLETE) {
            ws2812b_encoder->state = 1; // Switch to sending reset code
        }
        if (session_state & RMT_ENCODING_MEM_FULL) {
            *ret_state = session_state;
            return encoded_symbols;
        }
        // fall-through
    case 1: // Send reset code
        encoded_symbols += ws2812b_encoder->copy_encoder->encode(
            ws2812b_encoder->copy_encoder, channel, &ws2812b_encoder->reset_code,
            sizeof(rmt_symbol_word_t), &session_state);
        if (session_state & RMT_ENCODING_COMPLETE) {
            ws2812b_encoder->state = RMT_ENCODING_RESET;
            *ret_state = RMT_ENCODING_COMPLETE;
        }
        if (session_state & RMT_ENCODING_MEM_FULL) {
            *ret_state = session_state;
        }
        break;
    }
    return encoded_symbols;
}

static esp_err_t rmt_del_ws2812b_encoder(rmt_encoder_t *encoder)
{
    rmt_ws2812b_encoder_t *ws2812b_encoder = __containerof(encoder, rmt_ws2812b_encoder_t, base);
    rmt_del_encoder(ws2812b_encoder->bytes_encoder);
    rmt_del_encoder(ws2812b_encoder->copy_encoder);
    free(ws2812b_encoder);
    return ESP_OK;
}

static esp_err_t rmt_ws2812b_encoder_reset(rmt_encoder_t *encoder)
{
    rmt_ws2812b_encoder_t *ws2812b_encoder = __containerof(encoder, rmt_ws2812b_encoder_t, base);
    rmt_encoder_reset(ws2812b_encoder->bytes_encoder);
    rmt_encoder_reset(ws2812b_encoder->copy_encoder);
    ws2812b_encoder->state = RMT_ENCODING_RESET;
    return ESP_OK;
}

static esp_err_t rmt_new_ws2812b_encoder(rmt_encoder_handle_t *ret_encoder)
{
    esp_err_t ret = ESP_OK;
    rmt_ws2812b_encoder_t *encoder = NULL;

    encoder = calloc(1, sizeof(rmt_ws2812b_encoder_t));
    if (!encoder) {
        return ESP_ERR_NO_MEM;
    }

    encoder->base.encode = rmt_encode_ws2812b;
    encoder->base.del = rmt_del_ws2812b_encoder;
    encoder->base.reset = rmt_ws2812b_encoder_reset;

    // WS2812B uses GRB order, not RGB
    rmt_bytes_encoder_config_t bytes_encoder_config = {
        .bit0 = {
            .level0 = 1,
            .duration0 = NS_TO_RMT_TICKS(T0H_NS),  // Fixed overflow
            .level1 = 0,
            .duration1 = NS_TO_RMT_TICKS(T0L_NS),  // Fixed overflow
        },
        .bit1 = {
            .level0 = 1,
            .duration0 = NS_TO_RMT_TICKS(T1H_NS),  // Fixed overflow
            .level1 = 0,
            .duration1 = NS_TO_RMT_TICKS(T1L_NS),  // Fixed overflow
        },
        .flags.msb_first = 1  // MSB first
    };
    ret = rmt_new_bytes_encoder(&bytes_encoder_config, &encoder->bytes_encoder);
    if (ret != ESP_OK) {
        goto err;
    }

    // Reset code: both level0 and level1 are low
    rmt_copy_encoder_config_t copy_encoder_config = {};
    ret = rmt_new_copy_encoder(&copy_encoder_config, &encoder->copy_encoder);
    if (ret != ESP_OK) {
        goto err;
    }

    encoder->reset_code = (rmt_symbol_word_t) {
        .level0 = 0,
        .duration0 = US_TO_RMT_TICKS(RESET_US),  // Fixed overflow
        .level1 = 0,
        .duration1 = US_TO_RMT_TICKS(RESET_US),  // Fixed overflow
    };

    *ret_encoder = &encoder->base;
    return ESP_OK;

err:
    if (encoder) {
        if (encoder->bytes_encoder) {
            rmt_del_encoder(encoder->bytes_encoder);
        }
        if (encoder->copy_encoder) {
            rmt_del_encoder(encoder->copy_encoder);
        }
        free(encoder);
    }
    return ret;
}

ws2812b_handle_t ws2812b_init(const ws2812b_config_t *config)
{
    if (!config || config->led_count == 0) {
        ESP_LOGE(TAG, "Invalid configuration");
        return NULL;
    }

    ws2812b_dev_t *dev = calloc(1, sizeof(ws2812b_dev_t));
    if (!dev) {
        ESP_LOGE(TAG, "Failed to allocate device structure");
        return NULL;
    }

    dev->led_count = config->led_count;
    dev->brightness = config->max_brightness;
    dev->gpio_num = config->gpio_num;

    // Allocate pixel buffer
    dev->pixels = calloc(dev->led_count, sizeof(ws2812b_pixel_t));
    if (!dev->pixels) {
        ESP_LOGE(TAG, "Failed to allocate pixel buffer");
        free(dev);
        return NULL;
    }

    // Allocate persistent GRB buffer for RMT transmission
    dev->grb_buffer = malloc(dev->led_count * 3);
    if (!dev->grb_buffer) {
        ESP_LOGE(TAG, "Failed to allocate GRB buffer");
        free(dev->pixels);
        free(dev);
        return NULL;
    }

    // Create RMT TX channel
    rmt_tx_channel_config_t tx_config = {
        .gpio_num = config->gpio_num,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .mem_block_symbols = 64,
        .trans_queue_depth = 4,
    };

    if (rmt_new_tx_channel(&tx_config, &dev->channel) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create RMT channel");
        free(dev->pixels);
        free(dev);
        return NULL;
    }

    // Create WS2812B encoder
    if (rmt_new_ws2812b_encoder(&dev->encoder) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create encoder");
        rmt_del_channel(dev->channel);
        free(dev->pixels);
        free(dev);
        return NULL;
    }

    // Enable RMT channel
    if (rmt_enable(dev->channel) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to enable RMT channel");
        rmt_del_encoder(dev->encoder);
        rmt_del_channel(dev->channel);
        free(dev->pixels);
        free(dev);
        return NULL;
    }

    ESP_LOGI(TAG, "Initialized %d LEDs on GPIO%d", dev->led_count, config->gpio_num);
    return dev;
}

void ws2812b_deinit(ws2812b_handle_t handle)
{
    if (!handle) return;

    ws2812b_dev_t *dev = (ws2812b_dev_t *)handle;
    
    rmt_disable(dev->channel);
    rmt_del_encoder(dev->encoder);
    rmt_del_channel(dev->channel);
    free(dev->pixels);
    free(dev->grb_buffer);
    free(dev);
}

esp_err_t ws2812b_set_pixel(ws2812b_handle_t handle, uint16_t index,
                            uint8_t r, uint8_t g, uint8_t b)
{
    if (!handle) return ESP_ERR_INVALID_ARG;
    
    ws2812b_dev_t *dev = (ws2812b_dev_t *)handle;
    
    if (index >= dev->led_count) {
        return ESP_ERR_INVALID_ARG;
    }

    // Apply brightness scaling
    dev->pixels[index].r = (r * dev->brightness) / 255;
    dev->pixels[index].g = (g * dev->brightness) / 255;
    dev->pixels[index].b = (b * dev->brightness) / 255;

    return ESP_OK;
}

esp_err_t ws2812b_set_all(ws2812b_handle_t handle, uint8_t r, uint8_t g, uint8_t b)
{
    if (!handle) return ESP_ERR_INVALID_ARG;
    
    ws2812b_dev_t *dev = (ws2812b_dev_t *)handle;
    
    for (uint16_t i = 0; i < dev->led_count; i++) {
        ws2812b_set_pixel(handle, i, r, g, b);
    }

    return ESP_OK;
}

esp_err_t ws2812b_clear(ws2812b_handle_t handle)
{
    return ws2812b_set_all(handle, 0, 0, 0);
}

esp_err_t ws2812b_refresh(ws2812b_handle_t handle)
{
    if (!handle) return ESP_ERR_INVALID_ARG;
    
    ws2812b_dev_t *dev = (ws2812b_dev_t *)handle;
    
    // Convert RGB to GRB for WS2812B into the persistent buffer
    for (uint16_t i = 0; i < dev->led_count; i++) {
        dev->grb_buffer[i * 3 + 0] = dev->pixels[i].g;  // Green first
        dev->grb_buffer[i * 3 + 1] = dev->pixels[i].r;  // Red second
        dev->grb_buffer[i * 3 + 2] = dev->pixels[i].b;  // Blue third
    }

    rmt_transmit_config_t tx_config = {
        .loop_count = 0,
    };

    esp_err_t ret = rmt_transmit(dev->channel, dev->encoder, dev->grb_buffer,
                                 dev->led_count * 3, &tx_config);

    // Wait for RMT to finish reading the buffer
    rmt_tx_wait_all_done(dev->channel, portMAX_DELAY);
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to transmit data: %d", ret);
    }

    return ret;
}

esp_err_t ws2812b_set_brightness(ws2812b_handle_t handle, uint8_t brightness)
{
    if (!handle) return ESP_ERR_INVALID_ARG;
    
    ws2812b_dev_t *dev = (ws2812b_dev_t *)handle;
    dev->brightness = brightness;

    return ESP_OK;
}
