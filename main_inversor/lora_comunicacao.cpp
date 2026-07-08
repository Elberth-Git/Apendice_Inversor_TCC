#include "heltec.h"
#include "spwm.h"
#include "medicao.h"
#include "sensor_de_corrente.h"
#include "sd_logger.h"
#include "lora_comunicacao.h"

// =====================================================
// CONFIGURAÇÕES LORA
// =====================================================
#define BAND 915E6

const byte ENDERECO_A = 0x01; // Inversor
const byte ENDERECO_B = 0x02; // Controle remoto

unsigned long ultimoEnvioLoRa = 0;
const unsigned long intervaloEnvioLoRa = 3000;

// =====================================================
// DISPLAY OLED - STATUS SIMPLES
// =====================================================
void mostrarStatusOLED(String linha1, String linha2, String linha3) {
  Heltec.display->clear();
  Heltec.display->setTextAlignment(TEXT_ALIGN_LEFT);
  Heltec.display->setFont(ArialMT_Plain_10);

  Heltec.display->drawString(0, 0, "INVERSOR A");
  Heltec.display->drawString(0, 16, linha1);
  Heltec.display->drawString(0, 30, linha2);
  Heltec.display->drawString(0, 44, linha3);

  Heltec.display->display();
}

// =====================================================
// ENVIO DE PACOTES
// =====================================================
void enviarPacoteLoRa(String mensagem) {
  LoRa.beginPacket();
  LoRa.write(ENDERECO_A);
  LoRa.print(mensagem);
  LoRa.endPacket();

  LoRa.receive();
}

void enviarAckLoRa(String seq, String resposta) {
  String msg = "ACK;ID=A;";

  if (seq != "") {
    msg += "SEQ=" + seq + ";";
  }

  msg += "OK;";
  msg += resposta;

  enviarPacoteLoRa(msg);

  Serial.print("[LoRa] ACK enviado: ");
  Serial.println(msg);
}
// =====================================================
// EXTRAÇÃO DE VALOR DO COMANDO
// =====================================================
float extrairValor(String comando, String chave) {
  int pos = comando.indexOf(chave);

  if (pos < 0) {
    return NAN;
  }

  int inicio = pos + chave.length();
  int fim = comando.indexOf(';', inicio);

  if (fim < 0) {
    fim = comando.length();
  }

  String valor = comando.substring(inicio, fim);
  valor.trim();

  return valor.toFloat();
}

String extrairCampo(String texto, String chave) {
  int pos = texto.indexOf(chave);

  if (pos < 0) return "";

  int inicio = pos + chave.length();
  int fim = texto.indexOf(';', inicio);

  if (fim < 0) fim = texto.length();

  String valor = texto.substring(inicio, fim);
  valor.trim();

  return valor;
}

// =====================================================
// PROCESSAMENTO DOS COMANDOS RECEBIDOS
// =====================================================
void processarComandoLoRa(String comando) {
  comando.trim();
  String seq = extrairCampo(comando, "SEQ=");

  if (!comando.startsWith("CMD")) {
    Serial.println("[LoRa] Pacote ignorado. Nao e comando.");
    return;
  }

  // =====================================================
  // CMD;M=0.80
  // =====================================================
  if (comando.indexOf("M=") >= 0) {
    float novoM = extrairValor(comando, "M=");

    if (isnan(novoM)) {
      enviarAckLoRa(seq, "ERRO=M_INVALIDO");

      mostrarStatusOLED(
        "CMD invalido",
        "Erro em M",
        "ACK enviado"
      );

      return;
    }

    if (novoM < 0.0) novoM = 0.0;
    if (novoM > 1.0) novoM = 1.0;

    indiceModulacao = novoM;

    gerarTabelaSPWM(freqPortadora, freqSenoide, indiceModulacao);

    Serial.print("[CMD LoRa] M alterado para: ");
    Serial.println(indiceModulacao, 2);

    enviarAckLoRa(seq, "M=" + String(indiceModulacao, 2));

    mostrarStatusOLED(
      "CMD recebido",
      "M = " + String(indiceModulacao, 2),
      "ACK enviado"
    );
  }

  // =====================================================
  // CMD;FP=1200
  // =====================================================
  else if (comando.indexOf("FP=") >= 0) {
    float novaFP = extrairValor(comando, "FP=");

    if (isnan(novaFP)) {
      enviarAckLoRa(seq, "ERRO=FP_INVALIDA");

      mostrarStatusOLED(
        "CMD invalido",
        "Erro em FP",
        "ACK enviado"
      );

      return;
    }

    if (novaFP < 300.0) novaFP = 300.0;
    if (novaFP > 10000.0) novaFP = 10000.0;

    freqPortadora = novaFP;

    gerarTabelaSPWM(freqPortadora, freqSenoide, indiceModulacao);

    uint32_t novoPeriodo_us = 1000000.0 / freqPortadora;

    timerAlarm(timer, novoPeriodo_us, true, 0);

    Serial.print("[CMD LoRa] FP alterada para: ");
    Serial.print(freqPortadora, 0);
    Serial.println(" Hz");

    enviarAckLoRa(seq, "FP=" + String(freqPortadora, 0));

    mostrarStatusOLED(
      "CMD recebido",
      "FP = " + String(freqPortadora, 0) + " Hz",
      "ACK enviado"
    );
  }

  // =====================================================
  // CMD;REQ
  // =====================================================
  else if (comando.indexOf("REQ") >= 0) {

    Serial.println("[CMD LoRa] Solicitacao de telemetria recebida.");

    ultimoEnvioLoRa = 0;
    enviarTelemetriaLoRaInversorA();

    mostrarStatusOLED(
      "REQ recebido",
      "Telemetria enviada",
      "LoRa OK"
    );

    enviarAckLoRa(seq, "REQ");
  }

  else {
    enviarAckLoRa(seq, "ERRO=COMANDO_INVALIDO");

    mostrarStatusOLED(
      "CMD invalido",
      "Nao reconhecido",
      "ACK enviado"
    );
  }
}

// =====================================================
// INICIALIZAÇÃO DO LORA
// =====================================================
void initLoRaInversorA() {
  Serial.println();
  Serial.println("[LoRa] Inicializando Inversor A...");

  Heltec.begin(
    true,   // Display habilitado
    true,   // LoRa habilitado //true e false
    true,   // Serial habilitada
    true,   // PABOOST
    BAND
  );

  LoRa.setTxPower(14, RF_PACONFIG_PASELECT_PABOOST);
  LoRa.setSpreadingFactor(9);
  LoRa.setSignalBandwidth(915E6);
  LoRa.setCodingRate4(8);
  LoRa.setPreambleLength(12);
  LoRa.enableCrc();

  LoRa.receive();

  Serial.println("[LoRa] Iniciado.");
  Serial.println("[LoRa] Aguardando comandos do dispositivo B.");

  mostrarStatusOLED(
    "LoRa iniciado",
    "Aguardando B",
    "Modo recepcao"
  );
}

// =====================================================
// VERIFICA RECEBIMENTO LORA
// =====================================================
void verificarLoRaInversorA() {
  int packetSize = LoRa.parsePacket();

  if (!packetSize) {
    return;
  }

  byte origem = LoRa.read();

  String conteudo = "";

  while (LoRa.available()) {
    conteudo += (char)LoRa.read();
  }

  if (origem != ENDERECO_B) {
    Serial.println("[LoRa] Pacote ignorado: origem desconhecida.");

    mostrarStatusOLED(
      "Pacote ignorado",
      "Origem invalida",
      "LoRa RX"
    );

    return;
  }

  Serial.print("[LoRa] Comando recebido: ");
  Serial.println(conteudo);

  mostrarStatusOLED(
    "Comando recebido",
    "Processando...",
    "Origem B OK"
  );

  processarComandoLoRa(conteudo);

  LoRa.receive();
}

// =====================================================
// ENVIO DE TELEMETRIA
// =====================================================
void enviarTelemetriaLoRaInversorA() {
  if (millis() - ultimoEnvioLoRa < intervaloEnvioLoRa) {
    return;
  }

  ultimoEnvioLoRa = millis();

  float correnteRms = ultimaCorrenteRms;

  float tensaoEstimadaControle = calcularTensaoEstimadaControle();
  float tensaoCalculadaCarga = ultimaTensaoCalculadaCarga;

  float potenciaCalculadaCarga = ultimaPotenciaCalculadaCarga;

  String msg = "TEL;ID=A;";

  msg += "M=";
  msg += String(indiceModulacao, 2);

  msg += ";IRMS=";
  msg += String(correnteRms, 3);

  msg += ";VEST=";
  msg += String(tensaoEstimadaControle, 2);

  msg += ";VCARGA=";
  msg += String(tensaoCalculadaCarga, 2);

  msg += ";PCARGA=";
  msg += String(potenciaCalculadaCarga, 3);

  msg += ";FREQ=";
  msg += String(freqPortadora, 0);

  msg += ";SD=";
  msg += (sdOk ? "OK" : "OFF");

  msg += ";COL=";
  msg += (coletaAtiva ? "ON" : "OFF");

  msg += ";EST=";
  msg += (preAquecendo ? "PRE" : "RUN");

  enviarPacoteLoRa(msg);

  Serial.print("[LoRa TX] ");
  Serial.println(msg);
}

// =====================================================
// ENVIO DE ALERTAS
void enviarAlertaLoRa(
  const char* nivel,
  const char* codigo,
  const char* acao,
  float modulacao,
  float correnteRms,
  float correnteRef,
  float variacaoPct,
  float potenciaCalculadaCarga
);

void enviarAlertaLoRa(
  const char* nivel,
  const char* codigo,
  const char* acao,
  float modulacao,
  float correnteRms,
  float correnteRef,
  float variacaoPct,
  float potenciaCalculadaCarga
) {
  String msg = "ALERT;ID=A;";

  msg += "NIVEL=";
  msg += nivel;

  msg += ";ACAO=";
  msg += acao;

  msg += ";M=";
  msg += String(modulacao, 2);

  msg += ";IRMS=";
  msg += String(correnteRms, 3);

  msg += ";REF=";
  msg += String(correnteRef, 3);

  msg += ";VAR=";
  msg += String(variacaoPct, 1);

  msg += ";PCARGA=";
  msg += String(potenciaCalculadaCarga, 3);

  enviarPacoteLoRa(msg);

  Serial.print("[LORA ALERT] ");
  Serial.println(msg);
}