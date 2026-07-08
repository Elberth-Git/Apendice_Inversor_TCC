#include "serial_comandos.h"

#include "spwm.h"
#include "sensor_de_corrente.h"
#include "medicao.h"

// Processa os comandos enviados pela Serial

void lerSerial() {
  if (!Serial.available()) return;

  String entrada = Serial.readStringUntil('\n');
  entrada.trim();

  if (entrada.length() == 0) return;

  if (entrada == "ensaio_modulacao") {
    Serial.println("Comando recebido: iniciar ensaio oficial de modulacao.");
    iniciarEnsaioModulacao();
    return;
  }

  char comando = entrada.charAt(0);
  float valor = entrada.substring(1).toFloat();

  if (comando == 'm') {
    if (valor < 0.0) valor = 0.0;
    if (valor > 1.0) valor = 1.0;

    indiceModulacao = valor;
    gerarTabelaSPWM(freqPortadora, freqSenoide, indiceModulacao);

    Serial.print("Indice de modulacao: ");
    Serial.println(indiceModulacao);

    Serial.print("Tensao estimada pelo controle: ");
    Serial.print(calcularTensaoEstimadaControle());
    Serial.println(" V");
  }

  else if (comando == 'p') {
    if (valor < 0.0) valor = 0.0;
    if (valor > 1.0) valor = 1.0;

    dutyPreAquecimento = valor;

    Serial.print("Duty pre-aquecimento: ");
    Serial.println(dutyPreAquecimento);
  }

  else if (comando == 't') {
    if (valor < 0) valor = 0;

    tempoPreAquecimento_ms = (uint32_t)valor;

    Serial.print("Tempo pre-aquecimento: ");
    Serial.print(tempoPreAquecimento_ms);
    Serial.println(" ms");
  }

  else if (comando == 'c') {
    Serial.println("Comando de calibracao recebido.");
    Serial.println("ATENCAO: se a carga estiver sendo acionada, a calibracao ficara errada.");

    bool calibracaoOk = calibrateCurrentSensor();

    if (calibracaoOk) {
      Serial.println("Calibracao concluida com sucesso.");
    } else {
      Serial.println("Calibracao falhou. Offset anterior mantido.");
    }
  }

  else if (comando == 'o') {
    Serial.print("Offset ACS712 atual: ");
    Serial.println(acsOffset, 4);
  }

  else if (comando == 'x') {
    Serial.println("Comando recebido: iniciar ensaio oficial de modulacao.");
    iniciarEnsaioModulacao();
  }

  else {
    Serial.println("Comando invalido.");
    Serial.println("Comandos disponiveis:");
    Serial.println("m0.80              -> altera indice de modulacao");
    Serial.println("p0.70              -> altera duty de pre-aquecimento");
    Serial.println("t5000              -> altera tempo de pre-aquecimento");
    Serial.println("b12.4              -> altera barramento");
    Serial.println("x                  -> ensaio oficial de modulacao");
    Serial.println("ensaio_modulacao   -> ensaio oficial de modulacao");
  }
}