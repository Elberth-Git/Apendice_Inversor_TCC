#include "heltec.h"

#define BAND 915E6

const byte ENDERECO_A = 0x01; // Inversor
const byte ENDERECO_B = 0x02; // Receptor/controle

float correnteRms = 0.0;
float tensaoEstimadaControle = 0.0;
float tensaoCalculadaCarga = 0.0;
float potenciaCalculadaCarga = 0.0;
float indiceM = 0.0;
float freqPortadora = 0.0;

String statusSD = "OFF";
String statusColeta = "OFF";
String estadoInversor = "---";

int ultimoRSSI = 0;
unsigned long ultimoPacote_ms = 0;
unsigned long ultimoAvisoSemSinal_ms = 0;
int contadorPacotes = 0;

// =====================================================
// CONTROLE DE COMANDO COM ACK
// =====================================================
uint16_t seqComando = 0;

bool aguardandoAck = false;
uint16_t seqAguardandoAck = 0;
String ultimoComandoEnviado = "";

unsigned long instanteUltimoEnvioComando = 0;
const unsigned long timeoutAck_ms = 1500;

uint8_t tentativasComando = 0;
const uint8_t maxTentativasComando = 0;

// =====================================================
// EXTRAI VALOR DO PACOTE
// =====================================================
float extrairValor(String texto, String chave) {
  int pos = texto.indexOf(chave);

  if (pos < 0) return NAN;

  int inicio = pos + chave.length();
  int fim = texto.indexOf(';', inicio);

  if (fim < 0) fim = texto.length();

  String valor = texto.substring(inicio, fim);
  valor.trim();

  return valor.toFloat();
}

String extrairTexto(String texto, String chave) {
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
// ATUALIZA DISPLAY OLED
// =====================================================
void atualizarDisplay(String status) {
  Heltec.display->clear();

  Heltec.display->setTextAlignment(TEXT_ALIGN_LEFT);
  Heltec.display->setFont(ArialMT_Plain_10);

  Heltec.display->drawString(0, 0, "INVERSOR A - LoRa");

  Heltec.display->drawString(0, 12, "IRMS: " + String(correnteRms, 2) + " A");
  Heltec.display->drawString(0, 24, "VC: " + String(tensaoCalculadaCarga, 2) + " V");
  Heltec.display->drawString(64, 24, "PC: " + String(potenciaCalculadaCarga, 1) + " W");

  Heltec.display->drawString(0, 36, "M: " + String(indiceM, 2));
  Heltec.display->drawString(64, 36, "F: " + String(freqPortadora, 0));

  Heltec.display->drawString(0, 48, "RSSI: " + String(ultimoRSSI));
  Heltec.display->drawString(64, 48, status);

  Heltec.display->display();
}

// =====================================================
// ENVIA PACOTE BRUTO PARA A
// =====================================================
void enviarPacoteParaA(String mensagem) {
  LoRa.beginPacket();
  LoRa.write(ENDERECO_B);
  LoRa.print(mensagem);
  LoRa.endPacket();

  LoRa.receive();
}

// =====================================================
// ENVIA COMANDO COM SEQ E AGUARDA ACK
// =====================================================
void enviarComandoParaA(String corpoComando) {
  if (aguardandoAck) {
    Serial.println();
    Serial.println("[CMD] Ja existe comando aguardando ACK.");
    Serial.println("[CMD] Aguarde confirmacao ou timeout antes de enviar outro.");
    return;
  }

  seqComando++;

  String comando = "CMD;ID=B;SEQ=" + String(seqComando) + ";";
  comando += corpoComando;

  ultimoComandoEnviado = comando;
  seqAguardandoAck = seqComando;
  aguardandoAck = true;
  tentativasComando = 1;
  instanteUltimoEnvioComando = millis();

  enviarPacoteParaA(ultimoComandoEnviado);

  Serial.println();
  Serial.println("------------------------------------");
  Serial.println("COMANDO LoRa ENVIADO PARA A");
  Serial.print("SEQ: ");
  Serial.println(seqAguardandoAck);
  Serial.print("Tentativa: ");
  Serial.print(tentativasComando);
  Serial.print("/");
  Serial.println(maxTentativasComando);
  Serial.println(ultimoComandoEnviado);
  Serial.println("------------------------------------");

  atualizarDisplay("CMD ENV");
}

// =====================================================
// REENVIO AUTOMATICO SE ACK NAO CHEGAR
// =====================================================
void verificarTimeoutAck() {
  if (!aguardandoAck) return;

  if (millis() - instanteUltimoEnvioComando < timeoutAck_ms) {
    return;
  }

  if (tentativasComando >= maxTentativasComando) {
    Serial.println();
    Serial.println("========== FALHA NO COMANDO ==========");
    Serial.print("ACK nao recebido para SEQ=");
    Serial.println(seqAguardandoAck);
    Serial.println("Maximo de tentativas atingido.");
    Serial.println("======================================");

    aguardandoAck = false;
    ultimoComandoEnviado = "";
    atualizarDisplay("CMD FALHOU");
    return;
  }

  tentativasComando++;
  instanteUltimoEnvioComando = millis();

  enviarPacoteParaA(ultimoComandoEnviado);

  Serial.println();
  Serial.println("========== REENVIO DE COMANDO ==========");
  Serial.print("SEQ: ");
  Serial.println(seqAguardandoAck);
  Serial.print("Tentativa: ");
  Serial.print(tentativasComando);
  Serial.print("/");
  Serial.println(maxTentativasComando);
  Serial.println(ultimoComandoEnviado);
  Serial.println("========================================");

  atualizarDisplay("REENV CMD");
}

// =====================================================
// PROCESSA TELEMETRIA RECEBIDA DO A
// =====================================================
void processarTelemetria(String pacote) {
  float m = extrairValor(pacote, "M=");
  float irms = extrairValor(pacote, "IRMS=");
  float vest = extrairValor(pacote, "VEST=");
  float vcarga = extrairValor(pacote, "VCARGA=");
  float pcarga = extrairValor(pacote, "PCARGA=");
  float freq = extrairValor(pacote, "FREQ=");

  String sd = extrairTexto(pacote, "SD=");
  String col = extrairTexto(pacote, "COL=");
  String est = extrairTexto(pacote, "EST=");

  if (!isnan(m)) indiceM = m;
  if (!isnan(irms)) correnteRms = irms;
  if (!isnan(vest)) tensaoEstimadaControle = vest;
  if (!isnan(vcarga)) tensaoCalculadaCarga = vcarga;
  if (!isnan(pcarga)) potenciaCalculadaCarga = pcarga;
  if (!isnan(freq)) freqPortadora = freq;

  if (sd != "") statusSD = sd;
  if (col != "") statusColeta = col;
  if (est != "") estadoInversor = est;

  contadorPacotes++;
  ultimoPacote_ms = millis();

  Serial.print(pacote);
  Serial.print(";RSSI=");
  Serial.println(ultimoRSSI);

  atualizarDisplay("ONLINE");
}

// =====================================================
// PROCESSA ACK RECEBIDO DO A
// =====================================================
void processarACK(String pacote) {
  Serial.println();
  Serial.println("========== ACK RECEBIDO ==========");
  Serial.println(pacote);
  Serial.println("==================================");

  float seqRecebidoFloat = extrairValor(pacote, "SEQ=");

  if (!isnan(seqRecebidoFloat)) {
    uint16_t seqRecebido = (uint16_t)seqRecebidoFloat;

    if (aguardandoAck && seqRecebido == seqAguardandoAck) {
      Serial.print("[ACK] Confirmado SEQ=");
      Serial.println(seqRecebido);

      aguardandoAck = false;
      ultimoComandoEnviado = "";
      atualizarDisplay("ACK OK");
    } else {
      Serial.print("[ACK] SEQ recebido nao corresponde ao comando atual: ");
      Serial.println(seqRecebido);
      atualizarDisplay("ACK IGN");
    }
  } else {
    Serial.println("[ACK] ACK sem SEQ recebido. Confirmando comando pendente por compatibilidade.");

    if (aguardandoAck) {
      aguardandoAck = false;
      ultimoComandoEnviado = "";
    }

    atualizarDisplay("ACK");
  }
}

// =====================================================
// PROCESSA ALERTA RECEBIDO DO A
// =====================================================
void processarAlerta(String pacote) {
  Serial.print(pacote);
  Serial.print(";RSSI=");
  Serial.println(ultimoRSSI);

  String nivel = extrairTexto(pacote, "NIVEL=");
  String codigo = extrairTexto(pacote, "COD=");
  String acao = extrairTexto(pacote, "ACAO=");

  float m = extrairValor(pacote, "M=");
  float irms = extrairValor(pacote, "IRMS=");
  float ref = extrairValor(pacote, "REF=");
  float var = extrairValor(pacote, "VAR=");
  float pcarga = extrairValor(pacote, "PCARGA=");

  if (!isnan(m)) indiceM = m;
  if (!isnan(irms)) correnteRms = irms;
  if (!isnan(pcarga)) potenciaCalculadaCarga = pcarga;

  contadorPacotes++;
  ultimoPacote_ms = millis();

  Serial.println();
  Serial.println("========== ALERTA RECEBIDO ==========");
  Serial.print("Nivel: ");
  Serial.println(nivel);
  Serial.print("Codigo: ");
  Serial.println(codigo);
  Serial.print("Acao: ");
  Serial.println(acao);
  Serial.print("M: ");
  Serial.println(m, 2);
  Serial.print("Irms: ");
  Serial.print(irms, 3);
  Serial.println(" A");
  Serial.print("Referencia: ");
  Serial.print(ref, 3);
  Serial.println(" A");
  Serial.print("Variacao: ");
  Serial.print(var, 1);
  Serial.println(" %");
  Serial.print("Potencia carga: ");
  Serial.print(pcarga, 3);
  Serial.println(" W");
  Serial.print("RSSI: ");
  Serial.println(ultimoRSSI);
  Serial.println("=====================================");
  Serial.println();

  atualizarDisplay("ALERTA");
}

// =====================================================
// VERIFICA PACOTES LoRa
// =====================================================
void verificarLoRa() {
  int packetSize = LoRa.parsePacket();

  if (!packetSize) {
    return;
  }

  byte origem = LoRa.read();

  String conteudo = "";

  while (LoRa.available()) {
    conteudo += (char)LoRa.read();
  }

  ultimoRSSI = LoRa.packetRssi();

  if (origem != ENDERECO_A) {
    Serial.println("Pacote ignorado. Origem desconhecida.");
    LoRa.receive();
    return;
  }

  if (conteudo.startsWith("TEL")) {
    processarTelemetria(conteudo);
  }

  else if (conteudo.startsWith("ALERT")) {
    processarAlerta(conteudo);
  }

  else if (conteudo.startsWith("ACK")) {
    processarACK(conteudo);
  }

  else {
    Serial.println("Pacote desconhecido.");
    Serial.println(conteudo);
  }

  LoRa.receive();
}

// =====================================================
// COMANDOS VIA SERIAL DO DISPOSITIVO B
// =====================================================
void lerSerialComandos() {
  if (!Serial.available()) return;

  char comando = Serial.read();
  float valor = Serial.parseFloat();

  if (comando == 'm') {
    if (valor < 0.0) valor = 0.0;
    if (valor > 1.0) valor = 1.0;

    enviarComandoParaA("M=" + String(valor, 2));
  }

  else if (comando == 'f') {
    if (valor < 300.0) valor = 300.0;
    if (valor > 10000.0) valor = 10000.0;

    enviarComandoParaA("FP=" + String(valor, 0));
  }

  else if (comando == 'r') {
    enviarComandoParaA("REQ");
  }

  else if (comando == '\n' || comando == '\r') {
    // Ignora quebra de linha
  }

  else {
    Serial.println("Comando invalido.");
    Serial.println("Use:");
    Serial.println("m0.80  -> altera indice de modulacao");
    Serial.println("f1200  -> altera frequencia da portadora");
    Serial.println("f2400  -> altera frequencia da portadora");
    Serial.println("r      -> solicita telemetria");
  }
}

// =====================================================
// SETUP
// =====================================================
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("Dispositivo B - Supervisor LoRa");

  Heltec.begin(
    true,
    true,
    true,
    true,
    BAND
  );

  LoRa.setTxPower(14, RF_PACONFIG_PASELECT_PABOOST);
  LoRa.setSpreadingFactor(9);
  LoRa.setSignalBandwidth(915E6);
  LoRa.setCodingRate4(8);
  LoRa.setPreambleLength(12);
  LoRa.enableCrc();
  LoRa.receive();

  Heltec.display->clear();
  Heltec.display->setTextAlignment(TEXT_ALIGN_LEFT);
  Heltec.display->setFont(ArialMT_Plain_10);
  Heltec.display->drawString(0, 0, "Dispositivo B");
  Heltec.display->drawString(0, 14, "Supervisor LoRa");
  Heltec.display->drawString(0, 28, "Aguardando A...");
  Heltec.display->display();

  Serial.println("LoRa iniciado.");
  Serial.println();
  Serial.println("Comandos pela Serial:");
  Serial.println("m0.80  -> envia CMD;SEQ;M=0.80");
  Serial.println("f1200  -> envia CMD;SEQ;FP=1200");
  Serial.println("f2400  -> envia CMD;SEQ;FP=2400");
  Serial.println("r      -> solicita telemetria");
  Serial.println();
}

// =====================================================
// LOOP
// =====================================================
void loop() {
  verificarLoRa();

  lerSerialComandos();

  verificarTimeoutAck();

  if (millis() - ultimoPacote_ms > 5000 && ultimoPacote_ms != 0) {
    if (millis() - ultimoAvisoSemSinal_ms > 1000) {
      ultimoAvisoSemSinal_ms = millis();
      atualizarDisplay("SEM SINAL");
    }
  }
}