idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES esp_eth esp_netif esp_http_server nvs_flash driver ws2812b ld2420
)
