// Dispositivo B. Encaminha comandos da USB por LoRa e devolve telemetria e confirmações ao computador.
#include "radio_v2.h"
#include "portadora.h"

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

// CONTROLE DE COMANDO COM ACK
uint16_t seqComando = 0;

bool aguardandoAck = false;
uint16_t seqAguardandoAck = 0;
String ultimoComandoEnviado = "";

unsigned long instanteUltimoEnvioComando = 0;
const unsigned long timeoutAck_ms = 1500;

uint8_t tentativasComando = 0;
// A IHM gerencia os reenvios. B faz uma tentativa por solicitação.
const uint8_t maxTentativasComando = 1;

// EXTRAI VALOR DO PACOTE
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

// ATUALIZA DISPLAY OLED
String modoCal="OFF";
bool medidaOK=false;
void atualizarDisplay(String status) {
  Heltec.display->clear();

  Heltec.display->setTextAlignment(TEXT_ALIGN_LEFT);
  Heltec.display->setFont(ArialMT_Plain_10);

  Heltec.display->drawString(0, 0, String("Offset: ")+(status=="SEM SINAL"?"---":modoCal.c_str())+"  SD:"+(status=="SEM SINAL"?"---":statusSD.c_str()));

  // Só exibe medições válidas recebidas nos últimos cinco segundos.
  if(medidaOK && millis()-ultimoPacote_ms<=5000){
  Heltec.display->drawString(0, 12, "IRMS: " + String(correnteRms, 2) + " A");
  if(estadoInversor=="RUN"){
  Heltec.display->drawString(0, 24, "VC: " + String(tensaoCalculadaCarga, 2) + " V");
  Heltec.display->drawString(64, 24, "PC: " + String(potenciaCalculadaCarga, 1) + " W");

  }
  }else Heltec.display->drawString(0,12,"Sem medida valida");
  Heltec.display->drawString(0, 36, "M: " + String(indiceM, 2));
  Heltec.display->drawString(64, 36, "F: " + String(freqPortadora, 0));

  Heltec.display->drawString(0, 48, "RSSI: " + String(ultimoRSSI));
  Heltec.display->drawString(64, 48, status);

  Heltec.display->display();
}

// ENVIA PACOTE BRUTO PARA A
void enviarPacoteParaA(String mensagem) {
  if(!RadioV2::enviar(ENDERECO_B,mensagem)) return;
  size_t bytes=mensagem.length()+1;
  Serial.print("[LoRa TX] Tipo: CMD | Tamanho: ");
  Serial.print(bytes);
  Serial.println(" bytes");
}

// ENVIA COMANDO COM SEQ E AGUARDA ACK
void enviarComandoParaA(String corpoComando) {
  // Mantém uma única sequência pendente para associar o ACK ao pedido.
  if (aguardandoAck) {
    Serial.println();
    Serial.println("[CMD] Ja existe comando aguardando ACK.");
    Serial.println("[CMD] Aguarde confirmacao ou timeout antes de enviar outro.");
    return;
  }

  // Cada pedido novo recebe uma sequência própria, inclusive se repetir o valor anterior.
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

// REENVIO AUTOMATICO SE ACK NAO CHEGAR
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
    Serial.println("TIMEOUT;SEQ="+String(seqAguardandoAck));
    Serial.println("Sem ACK nesta tentativa. A IHM gerencia os reenvios.");
    Serial.println("======================================");

    aguardandoAck = false;
    ultimoComandoEnviado = "";
    atualizarDisplay("SEM ACK");
    return;
  }

  tentativasComando++;
  instanteUltimoEnvioComando = millis();

  // O reenvio conserva a sequência original para que o ACK ainda corresponda ao pedido.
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

// PROCESSA TELEMETRIA RECEBIDA DO A
void processarTelemetria(String pacote) {
  if(!pacote.startsWith("TEL;ID=A;")) return;
  modoCal=extrairTexto(pacote,";CAL=");
  if(modoCal!="AUTO" && modoCal!="FIXO" && modoCal!="OFF") modoCal="---";
  // Um pacote de diagnóstico pode chegar normalmente mesmo sem valores elétricos válidos.
  medidaOK=extrairTexto(pacote,";VALID=")=="1";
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
  // Acrescenta a potência recebida pelo rádio de B à telemetria encaminhada ao PC.
  Serial.print(";RSSI=");
  Serial.println(ultimoRSSI);

  // Durante a calibração, o motivo informado por A tem prioridade no visor.
  String causa=extrairTexto(pacote,";ZERR=");
  atualizarDisplay(causa.length()?causa:estadoInversor);
}

// PROCESSA ACK RECEBIDO DO A
void processarACK(String pacote) {
  if(!aguardandoAck) return;
  String prefixo="ACK;ID=A;SEQ="+String(seqAguardandoAck)+";";
  String corpo=ultimoComandoEnviado.substring(ultimoComandoEnviado.lastIndexOf(';')+1);
  // A confirmação positiva deve repetir a sequência e o ajuste solicitado.
  bool ok=pacote==prefixo+"OK;"+corpo;
  if(!ok && !pacote.startsWith(prefixo+"ERRO=")) return;
  Serial.println(pacote);
  aguardandoAck=false;
  ultimoComandoEnviado="";
  atualizarDisplay(ok?"ACK OK":"RECUSADO");
}

// VERIFICA PACOTES LoRa
void verificarLoRa() {
  int packetSize = LoRa.parsePacket();

  if (!packetSize) {
    return;
  }

  byte origem = LoRa.read();

  String conteudo = "";

  while (conteudo.length()<254 && LoRa.available()>0) {
    conteudo += (char)LoRa.read();
  }

  // O RSSI é medido no receptor e pertence ao pacote que acabou de chegar.
  ultimoRSSI = LoRa.packetRssi();

  // Descarta pacotes com endereço de origem diferente do dispositivo A.
  if (origem != ENDERECO_A) {
    Serial.println("Pacote ignorado. Origem desconhecida.");
    LoRa.receive();
    return;
  }

  int fimTipo = conteudo.indexOf(';');
  String tipo = (fimTipo >= 0) ? conteudo.substring(0, fimTipo) : conteudo;

  Serial.print("[LoRa RX] Tipo: ");
  Serial.print(tipo);
  Serial.print(" | Tamanho: ");
  Serial.print(packetSize);
  Serial.println(" bytes");

  if (conteudo.startsWith("TEL")) {
    processarTelemetria(conteudo);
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

// COMANDOS VIA SERIAL DO DISPOSITIVO B
void lerSerialComandos(){
  static String linha;
  static bool excesso=false;
  while(Serial.available()){
    char c=Serial.read();
    if(c=='\r') continue;
    if(c!='\n'){
      if(linha.length()<20) linha+=c; else excesso=true;
      continue;
    }
    String cmd=linha; linha="";
    // Descarta a linha inteira se o comando ultrapassar o limite do buffer.
    if(excesso){excesso=false;continue;}
    // Traduz os comandos curtos da USB para os campos usados no enlace LoRa.
    if(cmd=="r") enviarComandoParaA("REQ");
    else if(cmd.startsWith("f") && Portadora::ler(cmd.c_str()+1,cmd.length()-1))
      enviarComandoParaA("FP="+cmd.substring(1));
    else if(cmd.length()==5 && cmd[0]=='m' && cmd[2]=='.' && isDigit(cmd[1]) &&
            isDigit(cmd[3]) && isDigit(cmd[4]) && cmd.substring(1).toFloat()>=0.00f &&
            cmd.substring(1).toFloat()<=1.0f) enviarComandoParaA("M="+cmd.substring(1));
    else Serial.println("Comando invalido");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("Dispositivo B - Supervisor LoRa");

  RadioV2::preparar();
  Heltec.display->clear();
  Heltec.display->setTextAlignment(TEXT_ALIGN_LEFT);
  Heltec.display->setFont(ArialMT_Plain_10);
  Heltec.display->drawString(0, 0, "Dispositivo B");
  Heltec.display->drawString(0, 14, "Supervisor LoRa");
  Heltec.display->drawString(0, 28, "Aguardando A...");
  Heltec.display->display();

  if(RadioV2::ativo) Serial.println("LoRa iniciado.");
  Serial.println();
  Serial.println("Comandos pela Serial:");
  Serial.println("m0.00 a m1.00 -> modulacao de 0 a 100%");
  Serial.println("r      -> testa ACK sem atuar");
  Serial.println();
}

// LOOP
void loop() {
  static uint32_t ultimaRecuperacao=0;
  uint32_t agora=millis();
  // Se o rádio falhou localmente, aguarda três segundos antes de tentar inicializá-lo.
  if(!RadioV2::ativo){
    if(uint32_t(agora-RadioV2::tentativa)>=3000UL){
      ultimaRecuperacao=agora;
      RadioV2::iniciar();
    }
  }else{
    verificarLoRa();
    agora=millis();
    // Se a telemetria cessar, só reinicia o rádio quando não houver confirmação pendente.
    if(!aguardandoAck && uint32_t(agora-ultimoPacote_ms)>15000UL &&
       uint32_t(agora-ultimaRecuperacao)>15000UL){
      ultimaRecuperacao=agora;
      RadioV2::iniciar();
    }
  }

  lerSerialComandos();

  verificarTimeoutAck();

  if (millis() - ultimoPacote_ms > 6000 && ultimoPacote_ms != 0) {
    if (millis() - ultimoAvisoSemSinal_ms > 1000) {
      ultimoAvisoSemSinal_ms = millis();
      atualizarDisplay("SEM SINAL");
    }
  }
}