idf_component_register(
    SRCS "main.c" "board.c" "display.c" "buttons.c" "face.c" "audio.c" "font.c" "fonts.c" "settings.c" "ui.c"
         "wifi.c" "portal.c" "config.c" "server.c" "agent.c" "agent_art.c" "link.c" "touch.c" "power.c" "update.c"
    INCLUDE_DIRS "."
    EMBED_TXTFILES "portal.html"
    REQUIRES esp_lcd esp_driver_gpio esp_driver_ledc esp_driver_spi esp_driver_i2c esp_driver_i2s app_update
             nvs_flash esp_timer esp_wifi esp_netif esp_event esp_http_server esp_http_client esp-tls lwip
             esp_adc esp_driver_usb_serial_jtag mbedtls
)
