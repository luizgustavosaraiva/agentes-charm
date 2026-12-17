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
             esp_adc esp_driver_usb_serial_jtag esp_partition
)

# A tela da placa na compilação (PORT_DISPLAY_W e PORT_DISPLAY_WIDTH_UM, ports/include/board_info.h), lida do board.h da
# placa escolhida (a que o sdkconfig.defaults dela liga): o núcleo escolhe as letras pela densidade aqui, e o binário
# leva só as que a tela usa.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)  # na primeira passada do ESP-IDF ainda não há sdkconfig nem componente
  file(GLOB BOARD_DIRS LIST_DIRECTORIES true ${FW}/boards/*)
  set(BOARD_H "")
  foreach(dir ${BOARD_DIRS})
    if(EXISTS ${dir}/sdkconfig.defaults)
      file(STRINGS ${dir}/sdkconfig.defaults choice REGEX "^CONFIG_AG_BOARD_[A-Z0-9_]+=y$")
      string(REGEX REPLACE "=y$" "" choice "${choice}")
      if(choice)
        if(${choice})
          set(BOARD_H ${dir}/board.h)
        endif()
      endif()
    endif()
  endforeach()
  if(NOT BOARD_H)
    message(FATAL_ERROR "nenhuma pasta de boards/ corresponde à placa escolhida no sdkconfig")
  endif()
  foreach(key LCD_W LCD_WIDTH_UM)
    file(STRINGS ${BOARD_H} line REGEX "^#define BOARD_${key} +[0-9]+")
    string(REGEX REPLACE "^#define BOARD_${key} +([0-9]+).*$" "\\1" value "${line}")
    if(NOT value MATCHES "^[0-9]+$")
      message(FATAL_ERROR "${BOARD_H} não define BOARD_${key}")
    endif()
    set(BOARD_${key} ${value})
  endforeach()
  target_compile_definitions(${COMPONENT_LIB} PRIVATE PORT_DISPLAY_W=${BOARD_LCD_W}
                                                       PORT_DISPLAY_WIDTH_UM=${BOARD_LCD_WIDTH_UM})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${BOARD_H})
endif()
