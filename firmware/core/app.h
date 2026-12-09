#pragma once

// O gadget inteiro. A porta chama depois de ligar (app_main no ESP32, a tarefa do núcleo no simulador) e não volta.
void app_run(void);
