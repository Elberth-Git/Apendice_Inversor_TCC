// Verifica o estado do inversor antes de aplicar ajustes de frequência ou modulação.
#include "serial_comandos.h"
#include "portadora.h"
#include "comparar_zero.h"
#include "parametros.h"
#include "spwm.h"
#include "medicao.h"
#include "par_rms.h"
#include "lora_comunicacao.h"
#include "sensor_de_corrente.h"

static bool agendada=false;
static bool residualAlta=false;
static unsigned exibido=0;
static String linha;
static bool excesso=false;
static uint32_t inicioEspera=0;
static bool referenciaDisponivel(){
  return zeroConfirmado;
}
// A partida exige quatro janelas recentes e corrente residual dentro do limite.
static bool pronto(){
  return !pulsosAtivos && referenciaDisponivel() && !paradaSolicitada && !falhaPWM &&
         par.valida && par.quantidade==4 && millis()-par.fim<1000 &&
         isfinite(par.autoA) && par.autoA>=0 && par.autoA<=LIMITE_RMS_ZERO;
}
const char* estadoAtual(){
  if(residualAlta) return "RESIDUAL";
  if(agendada) return "PRONTO";
  if(paradaSolicitada && !falhaPWM) return "PARADO";
  if(!zeroConfirmado && !falhaPWM) return "DIAG";
  if(falhaPWM || !referenciaDisponivel()) return "FALHA";

  if(!pulsosAtivos) return "DIAG";
  if(preAquecendo) return "PRE";
  return MODO_BANCADA==1?"TESTE":"RUN";
}
void encerrar(const char* motivo){
  agendada=false;
  if(pulsosAtivos) bloquearPWM();
  // Mantém a parada registrada mesmo quando o cancelamento ocorre antes do primeiro pulso.
  paradaSolicitada=true;
  limparPar();
  limparAcumuladoresColeta();
  coletaAtiva=false; coletaFinalizada=true;
  Serial.println(motivo);
  mostrarStatusOLED(estadoAtual(),"Verificar saidas","Reset p/ reiniciar");
}
void verificarFalhasPWM(){
  if(!pulsosAtivos) return;
  if(falhaPWM){encerrar("Falha PWM.");return;}
  if(ticksPerdidos){falhaPWM=true;encerrar("Falha: atualizacoes PWM perdidas.");return;}
}
static void iniciar(){
  if(!pronto()){
    Serial.println("Partida recusada. Verifique zero, estado e janelas.");return;
  }
  // A partida local usa portadora de 1.200 Hz, referência de 60 Hz e modulação de 50%.
  configurarSPWM(1200,60,0.50f);
  preAquecendo=false; // Partida sem degrau de duty fixo.
  inicioPreAquecimento=millis();
  if(!iniciarRelogioPWM()){
    falhaPWM=true; bloquearPWM(); encerrar("Falha ao iniciar PWM.");return;
  }
  pulsosAtivos=true;
  inicioSistema_ms=millis();coletaFinalizada=false;coletaAtiva=false;
  iniciarEstabilizacaoNivel();
  Serial.println(estadoAtual());
  mostrarStatusOLED(estadoAtual(),"1200 Hz / M=50%","parar: via serial");
}
bool selecionarFrequencia(const String &valor){
  if(!referenciaDisponivel() || !pulsosAtivos || paradaSolicitada || falhaPWM || preAquecendo) return false;
  const uint32_t hz=Portadora::ler(valor.c_str(),valor.length());
  if(!hz) return false;
  // Um comando repetido não reinicia o período de estabilização.
  if(freqPortadora==hz) return true;
  if(!ajustarPortadora(hz)){
    encerrar("Falha ao ajustar portadora.");
    return false;
  }
  atualizarParametrosAmostragem();
  iniciarEstabilizacaoNivel();
  mostrarStatusOLED(estadoAtual(),valor+" Hz","parar: via serial");
  return !falhaPWM;
}
bool selecionarNivel(const String &valor){
  if(!referenciaDisponivel() || !pulsosAtivos || paradaSolicitada || falhaPWM || preAquecendo) return false;
  // Mesmo formato da IHM: 0.00 a 1.00 em centésimos.
  if(valor.length()!=4 || valor[1]!='.' || !isDigit(valor[2]) || !isDigit(valor[3])) return false;
  if(valor!="1.00" && valor[0]!='0') return false;
  const float m=valor.toFloat();
  if(indiceModulacao!=m){
    indiceModulacao=m;
    gerarTabelaSPWM(freqPortadora,freqSenoide,m);
    iniciarEstabilizacaoNivel();
  }
  return true;
}
void verificarPartida(){
  if(MODO_BANCADA!=2 || pulsosAtivos || paradaSolicitada || falhaPWM || !zeroConfirmado) return;
  // Conferir somente entre janelas. Atualizar o OLED no meio da coleta cria lacunas.
  if(contadorAmostras) return;
  if(par.valida && par.quantidade==4 && par.autoA>LIMITE_RMS_ZERO){
    const float residual=par.autoA;
    residualAlta=true;
    encerrar("Partida bloqueada: residual acima de 0.100 A.");
    mostrarStatusOLED("PWM bloqueado",String(residual,3)+" A sem PWM","Verifique o zero");
    return;
  }
  // Durante a contagem, cancela a partida se houver comando incompleto ou perda de validade.
  if(linha.length() || excesso || !pronto()){
    // Antes da contagem há até 10 s para validar as janelas. Durante a contagem, a perda de validade cancela a partida.
    if(agendada || millis()-inicioSistema_ms>=10000UL)
      encerrar("Partida cancelada: verificar janelas e serial.");
    return;
  }
  if(Serial.available()) return;
  if(!agendada){
    inicioEspera=millis();
    agendada=true;
    Serial.println("Pronto. PWM em 10 s. Cancelar com parar.");
  }
  uint32_t dt=millis()-inicioEspera;
  if(dt>=ESPERA_PULSOS_MS){
    agendada=false;
    iniciar();
    return;
  }
  unsigned segundos=(ESPERA_PULSOS_MS-dt+999UL)/1000UL;
  if(exibido!=segundos){
    exibido=segundos;
    mostrarStatusOLED("Pronto",String("PWM em ")+String(segundos)+" s","50%   1200 Hz");
  }
}
void lerSerial(){
  while(Serial.available()){
    char c=Serial.read();
    if(c=='\r')continue;
    // Acumula os caracteres até a quebra de linha, mesmo que cheguem em leituras separadas.
    if(c!='\n'){
      if(linha.length()<24) linha+=c;else excesso=true;
      continue;
    }
    String cmd=linha;linha="";
    if(excesso){excesso=false;return;}
    cmd.trim();
    if(cmd=="parar"){encerrar("Parada solicitada.");return;}
    if(cmd=="estado"){Serial.println(estadoAtual());return;}
    if(cmd.startsWith("f") && selecionarFrequencia(cmd.substring(1))){
      Serial.print("Portadora configurada (Hz): ");Serial.println(freqPortadora,0);return;
    }
    if(cmd.startsWith("m") && selecionarNivel(cmd.substring(1))){
      Serial.println("Nivel aceito.");return;
    }
    Serial.println("Comando bloqueado ou invalido.");return;
  }
}
