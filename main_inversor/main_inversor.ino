// Bibliotecas principais do projeto
#include <Arduino.h>

// Módulos desenvolvidos para o inversor
#include "spwm.h"               // Geração do SPWM e controle da ponte H
#include "sensor_de_corrente.h" // Leitura e calibração do ACS712
#include "sd_logger.h"          // Gravação dos resultados em CSV
#include "medicao.h"            // Coleta, cálculo RMS e potência
#include "serial_comandos.h"    // Ajustes em tempo real pela Serial
#include "lora_comunicacao.h"   // Comunicação LoRa com dispositivo B

// SETUP - executa uma única vez quando o ESP32 liga
void setup() {
  Serial.begin(115200);
  delay(1000);

  // Mensagens iniciais para acompanhar a partida pela Serial
  Serial.println();
  Serial.println("Ligando comando...");
  Serial.println("Inicializando sistema...");

  // Mantém a ponte H desligada antes de qualquer configuração
  manterSaidasDesligadas();

  // Configuração do ADC usado para ler o ACS712
  analogReadResolution(12);

  analogSetPinAttenuation(currentPin, ADC_11db);
  analogSetPinAttenuation(38, ADC_11db);

  Serial.println("Saidas PWM mantidas desligadas.");
  Serial.println("Leitura de tensao real removida.");
  Serial.println("Sistema mede corrente pelo ACS712.");
  Serial.println("Tensao estimada pelo controle: VEST = Vbarramento * indiceModulacao.");
  Serial.println("Tensao calculada da carga: VCARGA = IRMS * Rnominal.");
  Serial.println("Potencia calculada da carga: PCARGA = IRMS^2 * Rnominal.");
  Serial.println();

  // =====================================================
  // OFFSET FIXO DO ACS712
  // =====================================================
  // Offset determinado experimentalmente em corrente nula:
  // 1,9962 V | 2,0008 V | 2,0061 V
  // Média adotada: 2,0010 V

  Serial.println("=================================");
  Serial.println("OFFSET ACS712");
  Serial.println("=================================");
  Serial.println("Modo: offset fixo experimental");
  Serial.print("Offset ACS712 em uso: ");
  Serial.print(acsOffset, 4);
  Serial.println(" V");
  Serial.println();

// =====================================================
  // SD
  // =====================================================
  // Inicializa o cartão SD para salvar os dados em CSV
  initSD();


// LORA
  // Inicializa comunicação LoRa do inversor A
  initLoRaInversorA();


  // =====================================================
  // INÍCIO DO SPWM APÓS CALIBRAÇÃO
  // =====================================================
  // O SPWM só é iniciado depois da calibração do sensor
  Serial.println();
  Serial.println("Offset fixo carregado.");
  Serial.println("Agora o SPWM sera iniciado.");
  Serial.println("A ponte H podera ser acionada.");

  // Gera tabela senoidal e configura o MCPWM
  configurarSPWM(freqPortadora, freqSenoide, indiceModulacao);

  atualizarParametrosAmostragem();

  // Marca tempos de referência do sistema
  inicioPreAquecimento = millis();
  inicioSistema_ms = millis();
  preAquecendo = true;

  // Define o período do timer com base na frequência da portadora
  uint32_t periodo_us = 1000000.0 / freqPortadora;

  // Timer responsável por sinalizar a atualização do SPWM
  timer = timerBegin(1000000);
  timerAttachInterrupt(timer, &onTimer);
  timerAlarm(timer, periodo_us, true, 0);

  Serial.println("Sistema iniciado.");
  Serial.println("SPWM + coleta ativo.");
  Serial.println("Pre-aquecimento iniciado.");

  // Mostra os parâmetros iniciais do sistema
  Serial.print("Duty pre-aquecimento: ");
  Serial.println(dutyPreAquecimento);

  Serial.print("Tempo pre-aquecimento: ");
  Serial.print(tempoPreAquecimento_ms);
  Serial.println(" ms");

  Serial.print("Indice de modulacao inicial: ");
  Serial.println(indiceModulacao);

  Serial.print("V barramento: ");
  Serial.print(TENSAO_BARRAMENTO_V);
  Serial.println(" V");

  Serial.print("Tensao estimada inicial pelo controle: ");
  Serial.print(calcularTensaoEstimadaControle());
  Serial.println(" V");

  Serial.print("Resistencia nominal da carga: ");
  Serial.print(RESISTENCIA_NOMINAL_CARGA_OHM, 2);
  Serial.println(" ohms");

  Serial.println("Coleta inicia em 10 s e dura 60 s.");
  Serial.println();

 // Lista dos comandos disponíveis pela Serial
Serial.println("Comandos:");
Serial.println("-----------------------------------------");
Serial.println("m valor -> altera indice de modulacao");
Serial.println("p valor -> altera duty de pre-aquecimento");
Serial.println("t valor -> altera tempo de pre-aquecimento");
Serial.println("c       -> recalibra o ACS712 manualmente");
Serial.println("o       -> mostra offset do ACS712");
Serial.println("x       -> inicia ensaio oficial de modulacao");
Serial.println("-----------------------------------------");
Serial.println("Ensaio oficial:");
Serial.println("10 niveis (10% a 100%)");
Serial.println("1 s de estabilizacao + 5 s de coleta");
Serial.println("Duracao aproximada: 60 s");
Serial.println("-----------------------------------------");
}

// LOOP - executa continuamente depois do setup
void loop() {
  // Verifica se algum comando foi enviado pela Serial
  lerSerial();

  verificarLoRaInversorA();

  // Encerra o pré-aquecimento após o tempo configurado
  if (preAquecendo && millis() - inicioPreAquecimento >= tempoPreAquecimento_ms) {
    preAquecendo = false;
    Serial.println("Pre-aquecimento finalizado.");
    Serial.println("Entrando em SPWM normal pela tabela senoidal.");
  }

  // Quando o timer sinaliza, aplica o próximo ponto da tabela SPWM
  if (atualizarSPWM) {
    atualizarSPWM = false;
    aplicarSPWM();
  }

  // Atualiza a coleta de corrente, tensão estimada, RMS e potência
  atualizarColeta();

  enviarTelemetriaLoRaInversorA();
}