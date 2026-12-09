# O firmware é o núcleo (core/, C portátil), a porta do ESP32 (ports/esp32/) e a placa escolhida (boards/<placa>/,
# só pinos). O núcleo só enxerga ports/include: a regra é conferida por tools/check_core.sh.
set(FW ${CMAKE_CURRENT_LIST_DIR}/..)
file(GLOB CORE_SRCS ${FW}/core/*.c ${FW}/core/third_party/*.c)
file(GLOB PORT_SRCS ${FW}/ports/esp32/*.c)
idf_component_register(
    SRCS ${CORE_SRCS} ${PORT_SRCS}
    INCLUDE_DIRS ${FW}/core ${FW}/core/third_party ${FW}/ports/include ${FW}/ports/esp32 ${FW}/boards
    EMBED_TXTFILES ${FW}/ports/esp32/portal.html
    REQUIRES esp_lcd esp_driver_gpio esp_driver_ledc esp_driver_spi esp_driver_i2c esp_driver_i2s app_update
             nvs_flash esp_timer esp_wifi esp_netif esp_event esp_http_server esp_http_client esp-tls lwip
             esp_adc esp_driver_usb_serial_jtag
)
