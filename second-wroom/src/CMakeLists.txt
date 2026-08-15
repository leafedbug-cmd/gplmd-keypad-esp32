idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES
        bt
        esp_driver_rmt
        esp_driver_uart
        esp_event
        esp_http_server
        esp_netif
        esp_wifi
        nvs_flash
)
