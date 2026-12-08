idf_component_register(SRCS "http_server.c" "ota.c" "wifi_ap.c" "led_strip.c" "settings.c" "main.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES esp_driver_gpio
                                 esp_driver_rmt
                                 nvs_flash
                                 esp_wifi
                                 esp_netif
                                 esp_event
                                 esp_http_server
                                 app_update
                                 esp_app_format
                                 esp_partition
                                 json)
