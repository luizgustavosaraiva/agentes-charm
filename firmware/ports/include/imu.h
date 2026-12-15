// O acelerômetro da placa, quando ela tem (a Waveshare de 1,54" tem o QMI8658). Só o acelerômetro: o giroscópio fica
// desligado, porque gasta muito mais e os gestos do núcleo (core/gesture.h) não precisam dele.
#pragma once
#include <stdbool.h>

// false: a placa não tem o sensor, ou ele não respondeu (o núcleo segue sem os gestos).
bool imu_init(void);
// Liga ou desliga a medida. Desligado, o sensor fica no modo de espera (poucos µA).
void imu_power(bool on);
// A aceleração em g, já na ordem da tela: x para a direita, y para cima e z saindo da tela para quem olha (a tela
// para cima, na mesa, dá z perto de +1). false se não deu para ler.
bool imu_read(float a[3]);
