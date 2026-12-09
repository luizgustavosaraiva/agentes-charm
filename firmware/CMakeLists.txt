# agentes-gadget: firmware próprio para falar com o Lodi do agentes.chat.
cmake_minimum_required(VERSION 3.22)
# A versão do firmware vem de GADGET_FIRMWARE (main/server.h): a mesma no app e na descrição da imagem, que o
# gadget lê para dizer qual versão não deu certo depois de voltar à anterior.
file(STRINGS main/server.h GADGET_VERSION_LINE REGEX "define GADGET_FIRMWARE")
string(REGEX MATCH "\"([^\"]+)\"" _ "${GADGET_VERSION_LINE}")
set(PROJECT_VER "${CMAKE_MATCH_1}")
# Mudar a versão refaz a configuração (senão a imagem guardaria a versão anterior).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS main/server.h)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(agentes_gadget)
