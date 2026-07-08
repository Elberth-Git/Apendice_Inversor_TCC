#include "sensor_de_corrente.h"

// Pino analógico onde a saída do ACS712 está conectada
const int currentPin = 39;

// =====================================================
// PONTO DE MEDIÇÃO DA TENSÃO DE SAÍDA
// =====================================================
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
  float vAcs = vEsp / acsDividerFactor;

  return (acsOffset - vAcs) / acsSensitivity;
}

// Mede o offset real do ACS712 antes do acionamento da ponte H
bool calibrateCurrentSensor() {
  const uint16_t descarteInicial = 300;
  const uint16_t samples = 3000;
  const uint32_t timeout_ms = 15000;

  float soma = 0.0;
  float somaQuadrados = 0.0;
  uint16_t leiturasTotais = 0;
  uint16_t leiturasUsadas = 0;

  uint32_t inicio = millis();

  Serial.println("Calibrando ACS712...");
  Serial.println("SPWM desligado.");
  Serial.println("Ponte H sem acionamento.");
  Serial.println("Corrente no ACS712 deve ser 0 A.");
  Serial.println("Aguarde estabilizacao da fonte antes da leitura.");
  Serial.println();

  delay(3000);

  while (leiturasUsadas < samples) {
    if (millis() - inicio > timeout_ms) {
      Serial.println("Tempo limite da calibracao atingido.");
      break;
    }

    int adc = analogRead(currentPin);
    float vEsp = adcToVoltage(adc);
    float vAcs = vEsp / acsDividerFactor;

    leiturasTotais++;

    if (leiturasTotais <= descarteInicial) {
      delay(2);
      continue;
    }

    soma += vAcs;
    somaQuadrados += vAcs * vAcs;
    leiturasUsadas++;

    if (leiturasUsadas % 500 == 0) {
      Serial.print("Calibrando... ");
      Serial.print(leiturasUsadas);
      Serial.println(" amostras validas");
    }

    delay(2);
  }

  if (leiturasUsadas < 1000) {
    Serial.println("Falha: poucas amostras validas.");
    Serial.println("Mantendo offset anterior.");
    return false;
  }

  float novoOffset = soma / leiturasUsadas;

  float variancia = (somaQuadrados / leiturasUsadas) - (novoOffset * novoOffset);
  if (variancia < 0) variancia = 0;

  float desvio = sqrt(variancia);

  Serial.print("Offset calculado: ");
  Serial.println(novoOffset, 4);

  Serial.print("Desvio durante calibracao: ");
  Serial.println(desvio, 5);

  if (novoOffset < 1.80 || novoOffset > 2.20) {
    Serial.println("ERRO: Offset inválido.");
    Serial.println("Possíveis causas:");
    Serial.println("- Corrente diferente de zero durante a calibração");
    Serial.println("- Fonte instável");
    Serial.println("- Ruído no ADC");
    Serial.println("- Problema no sensor ACS712");
    Serial.println("Mantendo offset anterior.");
    return false;
  }

  if (desvio > 0.015) {
    Serial.println("Ruido elevado durante calibracao.");
    Serial.println("Mantendo offset anterior.");
    return false;
  }

  acsOffset = novoOffset;

  Serial.println("CALIBRACAO FINALIZADA");
  Serial.print("Offset ACS712 em uso: ");
  Serial.println(acsOffset, 4);

  return true;
}