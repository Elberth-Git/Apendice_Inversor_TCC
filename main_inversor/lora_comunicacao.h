#ifndef LORA_COMUNICACAO_H
#define LORA_COMUNICACAO_H

#include <Arduino.h>

void initLoRaInversorA();
void verificarLoRaInversorA();
void enviarTelemetriaLoRaInversorA();

void enviarAlertaLoRa(
  const char* nivel,
  const char* codigo,
  const char* acao,
  float modulacao,
  float correnteRms,
  float correnteRef,
  float variacaoPct,
  float potenciaMedia
);

#endif