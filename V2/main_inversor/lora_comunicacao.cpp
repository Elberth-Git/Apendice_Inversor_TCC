// Processa comandos e associa cada confirmação ao número de sequência recebido.
#include "serial_comandos.h"
#include "comparar_zero.h"
#include "par_rms.h"
#include "radio_v2.h"
#include "spwm.h"
#include "medicao.h"
#include "sensor_de_corrente.h"
#include "sd_logger.h"
#include "lora_comunicacao.h"

// CONFIGURAÇÕES LORA
#define BAND 915E6

const byte ENDERECO_A = 0x01; // Inversor
const byte ENDERECO_B = 0x02; // Controle remoto

unsigned long ultimoEnvioLoRa = 0;
const unsigned long intervaloEnvioLoRa = 3000;

// DISPLAY OLED - STATUS SIMPLES
void mostrarStatusOLED(String linha1, String linha2, String linha3) {
  Heltec.display->clear();
  Heltec.display->setTextAlignment(TEXT_ALIGN_LEFT);
  Heltec.display->setFont(ArialMT_Plain_10);

  Heltec.display->drawString(0, 0, String("Offset: ")+modoZero()+"  SD:"+(sdOk?"OK":"OFF"));
  Heltec.display->drawString(0, 16, linha1);
  Heltec.display->drawString(0, 30, linha2);
  Heltec.display->drawString(0, 44, linha3);

  Heltec.display->display();
}

// ENVIO DE PACOTES
bool enviarPacoteLoRa(const String &mensagem) {
  return RadioV2::enviar(ENDERECO_A,mensagem);
}

void enviarAckLoRa(String seq, String resposta) {
  String msg = "ACK;ID=A;";

  if (seq != "") {
    msg += "SEQ=" + seq + ";";
  }

  // Somente comandos aceitos recebem o marcador OK na resposta.
  if(!resposta.startsWith("ERRO=")) msg += "OK;";
  msg += resposta;

  if(!enviarPacoteLoRa(msg)) return;

  Serial.print("[LoRa] ACK enviado: ");
  Serial.println(msg);
}
// EXTRAÇÃO DE VALOR DO COMANDO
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

// PROCESSAMENTO DOS COMANDOS RECEBIDOS
void processarComandoLoRa(String comando){
  comando.trim();
  String seq=extrairCampo(comando,"SEQ=");
  if(!seq.length() || seq.length()>5) return;
  for(unsigned i=0;i<seq.length();++i) if(!isDigit(seq[i])) return;
  // Exige o identificador de B e a sequência antes de interpretar o ajuste.
  String prefixo="CMD;ID=B;SEQ="+seq+";";
  if(!comando.startsWith(prefixo)) return;
  String corpo=comando.substring(prefixo.length());
  // REQ confirma a comunicação sem alterar a frequência ou a modulação.
  if(corpo=="REQ"){enviarAckLoRa(seq,"REQ");return;}
  if(corpo.startsWith("FP=") && selecionarFrequencia(corpo.substring(3))){
    enviarAckLoRa(seq,corpo);return;
  }
  if(corpo.startsWith("M=") && selecionarNivel(corpo.substring(2))){
    enviarAckLoRa(seq,corpo);return;
  }
  enviarAckLoRa(seq,"ERRO=BLOQUEADO");
}

void initLoRaInversorA() {
  Serial.println();
  Serial.println("[LoRa] Inicializando Inversor A...");

  RadioV2::preparar();
  if(!RadioV2::ativo) return;
  Serial.println("[LoRa] Aguardando comandos do dispositivo B.");

  mostrarStatusOLED(
    "LoRa iniciado",
    "Aguardando B",
    "Modo recepcao"
  );
}

// VERIFICA RECEBIMENTO LORA
void verificarLoRaInversorA() {
  if(!RadioV2::ativo) return;
  static uint32_t consulta=0;
  // Limita as consultas ao rádio para deixar tempo livre para a aquisição do ADC.
  if(millis()-consulta<5) return;
  consulta=millis();
  int packetSize = LoRa.parsePacket();

  if (!packetSize) {
    return;
  }

  byte origem = LoRa.read();

  String conteudo = "";

  while (conteudo.length()<254 && LoRa.available()>0) {
    conteudo += (char)LoRa.read();
  }

  if (origem != ENDERECO_B) {
    Serial.println("[LoRa] Pacote ignorado: origem desconhecida.");

    mostrarStatusOLED(
      "Pacote ignorado",
      "Origem invalida",
      "LoRa RX"
    );
    LoRa.receive();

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

// ENVIO DE TELEMETRIA
void enviarTelemetriaLoRaInversorA() {
  if (millis() - ultimoEnvioLoRa < intervaloEnvioLoRa) {
    return;
  }

  // Prioriza a transmissão entre janelas, limitada pelo tempo desde o último envio.
  if(contadorAmostras && !paradaSolicitada && !falhaPWM && millis()-ultimoEnvioLoRa<3500UL) return; // entre janelas
  ultimoEnvioLoRa=millis();
  if(!RadioV2::ativo && !RadioV2::iniciar()) return;
  const uint32_t idade=millis()-par.fim;
  // VALID exige quatro janelas e uma atualização há menos de um segundo.
  bool ok=(zeroConfirmado || usaFixo) && par.valida && !falhaPWM && !paradaSolicitada && par.quantidade==4 && idade<1000 && !aguardandoEstabilizacao && !preAquecendo;
  // Com VALID igual a zero, os zeros enviados não representam medições.
  const float a=ok?par.autoA:0, f=ok?par.fixoA:0;
  const float va=calcularTensaoCalculadaCarga(a),pa=calcularPotenciaCalculadaCarga(a);
  const float vf=calcularTensaoCalculadaCarga(f),pf=calcularPotenciaCalculadaCarga(f);
  char tel[255];
  int n=snprintf(tel,sizeof(tel),
    "TEL;ID=A;M=%.2f;IRMS=%.4f;VEST=%.2f;VCARGA=%.3f;PCARGA=%.4f;FREQ=%.0f;SD=%s;COL=%s;EST=%s;"
    "VALID=%d;J=%lu;AGE=%lu;FS=%lu;GAP=%lu;ZERO=%.5f;DP=%.5f;ZF=%.4f;IFX=%.4f;VFX=%.3f;PFX=%.4f;NJ=%u;CAL=%s",
    indiceModulacao,a,calcularTensaoEstimadaControle(),va,pa,freqPortadora,
    sdOk?"OK":"OFF",coletaAtiva&&sdOk&&!preAquecendo?"ON":"OFF",estadoAtual(),
    int(ok),(unsigned long)par.j,(unsigned long)idade,(unsigned long)par.fs,(unsigned long)par.gap,
    acsOffset,dpZero,ZERO_FIXO_V,f,vf,pf,par.quantidade,modoZero());
  // Enquanto o zero está em avaliação, ZERR e ZT informam o motivo e a tentativa atual.
  if(!zeroConfirmado){
    n=snprintf(tel,sizeof(tel),"TEL;ID=A;M=0.00;IRMS=0;VEST=0;VCARGA=0;PCARGA=0;FREQ=1200;SD=%s;COL=OFF;EST=%s;VALID=0;J=0;AGE=0;FS=0;GAP=0;ZERO=%.5f;DP=%.5f;ZF=2.0010;IFX=0;VFX=0;PFX=0;NJ=0;CAL=OFF;ZERR=%s;ZT=%u",
      sdOk?"OK":"OFF",estadoAtual(),candidatoZero,ruidoZero,motivoZero,tentativaZero);
  }
  if(n<0 || n>253){
    // Mesmo esquema, sem medidas, para manter a supervisao em caso de estouro.
    ok=false;
    snprintf(tel,sizeof(tel),"TEL;ID=A;M=%.2f;IRMS=0;VEST=0;VCARGA=0;PCARGA=0;FREQ=%.0f;SD=%s;COL=OFF;EST=%s;VALID=0;J=0;AGE=0;FS=0;GAP=0;ZERO=%.5f;DP=0;ZF=2.0010;IFX=0;VFX=0;PFX=0;NJ=0;CAL=%s",
      indiceModulacao,freqPortadora,sdOk?"OK":"OFF",estadoAtual(),acsOffset,modoZero());
  }
  if(!enviarPacoteLoRa(String(tel))) return;
  Serial.printf("[LoRa TX] %s\n",tel);
  if(ok){
    Serial.printf("FIXO zero=%.5f V | IRMS=%.5f A | VCARGA=%.4f V | PCARGA=%.5f W\n",ZERO_FIXO_V,f,vf,pf);
    Serial.printf("USADO zero=%.5f V | IRMS=%.5f A | VCARGA=%.4f V | PCARGA=%.5f W\n",acsOffset,a,va,pa);
  }else Serial.println("Sem quatro janelas validas recentes; ignorar campos de medicao.");
}
