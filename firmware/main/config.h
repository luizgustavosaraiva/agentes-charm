#pragma once
#include <stdbool.h>

// Endereço do servidor agentes.chat: o Cloud por padrão ou um self-hosted.
#define CONFIG_DEFAULT_SERVER "https://app.agentes.chat"

void config_server(char *out, int size);
// Aceita http:// ou https:// seguido de um host; tira a barra do fim. false se inválido.
bool config_set_server(const char *url);
