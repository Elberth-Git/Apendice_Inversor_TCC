#ifndef SENSOR_DE_CORRENTE_H
#define SENSOR_DE_CORRENTE_H

#include <Arduino.h>

// Pino analógico usado para ler a saída do ACS712
extern const int currentPin;

// Referência e resolução usadas na conversão ADC para tensão
extern const float adcRef;
extern const float adcMax;

// Parâmetros do circuito de leitura do ACS712
extern const float acsDividerFactor; // Fator do divisor na saída do sensor
extern const float acsSensitivity;   // Sensibilidade do ACS712 5A
extern float acsOffset;              // Offset medido na calibração

// Canal reservado para leitura direta. A telemetria atual estima a tensão pela corrente e pela resistência.
extern const int pontoTensaoSaidaPin;
extern float tensaoSaidaMedida;

float lerTensaoSaida();

float lerTensaoSaida();

// Converte leitura ADC para tensão no pino do ESP32
float adcToVoltage(int adc);

// Calcula a corrente instantânea a partir do ACS712
float calcularCorrenteACS();
#endif
