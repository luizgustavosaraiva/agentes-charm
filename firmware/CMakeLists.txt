# agentes-charm: firmware próprio para falar com o Lodi do agentes.chat.
cmake_minimum_required(VERSION 3.22)
# A versão do firmware vem de CHARM_FIRMWARE (core/server.h): a mesma no app e na descrição da imagem, que o
# Charm lê para dizer qual versão não deu certo depois de voltar à anterior.
file(STRINGS core/server.h CHARM_VERSION_LINE REGEX "define CHARM_FIRMWARE")
string(REGEX MATCH "\"([^\"]+)\"" _ "${CHARM_VERSION_LINE}")
set(PROJECT_VER "${CMAKE_MATCH_1}")
# Mudar a versão refaz a configuração (senão a imagem guardaria a versão anterior).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS core/server.h)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(agentes_charm)
