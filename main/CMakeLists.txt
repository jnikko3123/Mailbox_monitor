idf_component_register(SRCS "main.c" "ld2420.c" "ws2812b.c" "camera.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_http_client esp_driver_gpio esp_driver_uart esp_netif
                       PRIV_REQUIRES esp_driver_rmt esp_eth esp_http_server nvs_flash esp_event
                                     esp_driver_cam esp_driver_isp esp_driver_jpeg esp_driver_i2c)
