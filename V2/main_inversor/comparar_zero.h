#pragma once
#include <Arduino.h>
constexpr float ZERO_FIXO_V=2.0010f; // somente comparação
// Corrente RMS máxima admitida com os pulsos desligados, em ampères.
constexpr float LIMITE_RMS_ZERO=0.100f;
extern bool usaFixo;
extern float dpZero;
extern unsigned tentativaZero;
extern const char* motivoZero;
// Durante as tentativas, a IHM recebe o zero candidato e seu desvio padrão em volts.
extern float candidatoZero, ruidoZero;
const char* modoZero();
bool calibrarNaPartida();
