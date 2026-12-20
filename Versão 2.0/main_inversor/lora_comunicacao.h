#ifndef LORA_COMUNICACAO_H
#define LORA_COMUNICACAO_H

#include <Arduino.h>

void mostrarStatusOLED(String linha1, String linha2, String linha3);
void initLoRaInversorA();
// Recebe pedidos de B e devolve o resultado pelo número de sequência do comando.
void verificarLoRaInversorA();
// A telemetria periódica inclui o diagnóstico mesmo sem uma medição válida.
void enviarTelemetriaLoRaInversorA();

#endif