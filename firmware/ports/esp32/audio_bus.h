// O barramento I2C dos codecs, que outros chips da placa também usam (o toque). Só da porta do ESP32.
#pragma once
#include "driver/i2c_master.h"

i2c_master_bus_handle_t audio_i2c_bus(void);
