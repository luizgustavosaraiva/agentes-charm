# O firmware é o núcleo (core/, C portátil), a porta do ESP32 (ports/esp32/) e a placa escolhida (boards/<placa>/,
# só pinos). O núcleo só enxerga ports/include: a regra é conferida por tools/check_core.sh.
set(FW ${CMAKE_CURRENT_LIST_DIR}/..)
file(GLOB CORE_SRCS ${FW}/core/*.c ${FW}/core/third_party/*.c)
file(GLOB PORT_SRCS ${FW}/ports/esp32/*.c)
# O portal vai minificado e em gzip para a flash; o fonte legível fica em ports/esp32/portal.html (build.sh sempre reconfigura).
set(PORTAL ${CMAKE_BINARY_DIR}/portal/portal.html)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/portal)
execute_process(COMMAND ${PYTHON} ${FW}/tools/minify_portal.py ${FW}/ports/esp32/portal.html ${PORTAL}
                RESULT_VARIABLE PORTAL_OK)
if(NOT PORTAL_OK EQUAL 0)
  message(FATAL_ERROR "não deu para minificar o portal (tools/minify_portal.py)")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${FW}/ports/esp32/portal.html ${FW}/tools/minify_portal.py)
idf_component_register(
    SRCS ${CORE_SRCS} ${PORT_SRCS}
    INCLUDE_DIRS ${FW}/core ${FW}/core/third_party ${FW}/ports/include ${FW}/ports/esp32 ${FW}/boards
    EMBED_FILES ${PORTAL}.gz
    REQUIRES esp_lcd esp_driver_gpio esp_driver_ledc esp_driver_spi esp_driver_i2c esp_driver_i2s app_update
             nvs_flash esp_timer esp_wifi esp_netif esp_event esp_http_server esp_http_client esp-tls lwip
             esp_adc esp_driver_usb_serial_jtag
)
