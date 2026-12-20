// Define os parâmetros do sensor de corrente e da conversão do ADC.
#include "sensor_de_corrente.h"

// Pino analógico onde a saída do ACS712 está conectada
const int currentPin = 39;

// PONTO DE MEDIÇÃO DA TENSÃO DE SAÍDA
// GPIO reservado para futura leitura da tensão de saída
// do inversor, após divisor resistivo 3,3 MΩ / 1,1 MΩ.

const int pontoTensaoSaidaPin = 38;
float tensaoSaidaMedida = 0.0f;

const float divisorSuperiorTensaoSaida = 3300000.0f; // 3,3 MΩ
const float divisorInferiorTensaoSaida = 1100000.0f; // 1,1 MΩ

const float fatorDivisorTensaoSaida =
    divisorInferiorTensaoSaida /
    (divisorSuperiorTensaoSaida + divisorInferiorTensaoSaida);



// Parâmetros usados para converter ADC em tensão
const float adcRef = 3.3;
const float adcMax = 4095.0;

// Offset obtido experimentalmente (3 calibrações consecutivas)
const float ACS_OFFSET_FIXO = 2.0010;

// Offset utilizado pelos cálculos
// A calibração aceita na partida substitui este valor inicial.
float acsOffset = ACS_OFFSET_FIXO;

// Parâmetros elétricos do ACS712 e do divisor de tensão
const float acsDividerFactor = 0.4; // Corrige a tensão reduzida pelo divisor
const float acsSensitivity = 0.185; // Sensibilidade do ACS712 5A em V/A

// Converte o valor lido pelo ADC para tensão no pino do ESP32
float adcToVoltage(int adc) {
  return adc * (adcRef / adcMax);
}

// Lê o ponto de medição da tensão de saída do inversor.
// Esta função está preparada para uso futuro e não altera
// o funcionamento atual do protótipo enquanto não for chamada.
float lerTensaoSaida()
{
  const uint8_t numeroAmostras = 32;

  long soma = 0;

  for (uint8_t i = 0; i < numeroAmostras; i++)
  {
    soma += analogRead(pontoTensaoSaidaPin);
  }

  float adcMedio = soma / (float)numeroAmostras;

  float tensaoNoADC = adcToVoltage(adcMedio);

  tensaoSaidaMedida =
      tensaoNoADC / fatorDivisorTensaoSaida;

  return tensaoSaidaMedida;
}

// Calcula a corrente instantânea usando a tensão lida no ACS712
float calcularCorrenteACS() {
  int adc = analogRead(currentPin);
  float vEsp = adcToVoltage(adc);
  // Reconstrói a tensão na saída do ACS712 antes de descontar o zero.
  float vAcs = vEsp / acsDividerFactor;

  // Nesta convenção, valores abaixo do zero calibrado representam corrente positiva.
  return (acsOffset - vAcs) / acsSensitivity;
}
