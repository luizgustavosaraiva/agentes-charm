#pragma once
#include <stdbool.h>

// Endereço do servidor agentes.chat: o Cloud por padrão ou um self-hosted.
#define CONFIG_DEFAULT_SERVER "https://app.agentes.chat"

void config_server(char *out, int size);
// Aceita http:// ou https:// seguido de um host; tira a barra do fim. false se inválido.
bool config_set_server(const char *url);

// O convite do agentes.chat (K7Q4-ZP3M), trazido pela página de instalação: vai uma vez, no próximo pedido de código,
// e a pessoa que o fez recebe o pedido no app. Só letras, números e hífen; false se não for um convite.
bool config_set_invite(const char *code);
// O convite guardado ("" se não há).
void config_invite(char *out, int size);
void config_clear_invite(void);
