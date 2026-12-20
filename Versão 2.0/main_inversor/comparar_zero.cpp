// Avalia a estabilidade do sinal do sensor antes de aceitar o offset de partida.
#include <string.h>
#include <Arduino.h>
#include <math.h>
#include "comparar_zero.h"
#include "sensor_de_corrente.h"
#include "medicao.h"
#include "serial_comandos.h"
#include "lora_comunicacao.h"
#include "spwm.h"

bool usaFixo=false;
float dpZero=0, candidatoZero=0, ruidoZero=0;
unsigned tentativaZero=0;
const char* motivoZero="INICIO";
const char* modoZero(){return zeroConfirmado?"AUTO":"OFF";}

namespace {
struct Estat {
  unsigned n=0;
  double media=0,m2=0;
  void incluir(double v){
    // Atualiza média e soma dos desvios quadráticos sem armazenar todas as amostras.
    const double delta=v-media;
    media+=delta/++n;
    m2+=delta*(v-media);
  }
  double dp() const {return sqrt(fmax(0.0,m2/n));}
};

bool livre(){
  lerSerial();
  return !pulsosAtivos && !paradaSolicitada && !falhaPWM;
}
bool intervalo(unsigned ms){
  // Divide a espera para atender à parada pela serial e atualizar a telemetria.
  for(unsigned i=0;i<ms;i+=50){
    if(!livre()) return false;
    enviarTelemetriaLoRaInversorA();
    delay(50);
  }
  return livre();
}

// Janela sem escrita em SD, rádio ou display durante a amostragem.
const char* medir(Estat &e){
  uint32_t inicio=micros(),ultimo=inicio,tempo=0,gap=0;
  do {
    uint32_t agora=micros(),dt=agora-ultimo;
    if(e.n && dt<intervaloAmostra_us) continue;
    if(dt>gap) gap=dt;
    ultimo=agora;
    int adc=analogRead(currentPin);
    if(adc<=0 || adc>=4095) return "SAT";
    e.incluir(adcToVoltage(adc)/acsDividerFactor);
    tempo=agora-inicio;
  }while(tempo<250000UL);
  // Rejeita janelas com lacunas longas ou taxa efetiva inferior a 2.400 amostras por segundo.
  if(gap>2000 || tempo>260000 || e.n<100 ||
     (e.n-1)*1000000ULL<2400ULL*tempo) return "TEMPO";
  return nullptr;
}

const char* rodada(){
  double total=0,soma=0,variacao=0;
  double menor=100,maior=-100;
  unsigned boas=0,perdidas=0;
  // Quatro janelas estimam o zero e outras quatro verificam a corrente residual.
  while(boas<8){
    if(!livre()) return "PARADO";
    Estat e;
    const char* erro=medir(e);
    delay(2);
    if(!livre()) return "PARADO";
    if(erro){
      // Tolera até duas perdas por temporização em cada rodada.
      if(!strcmp(erro,"TEMPO") && ++perdidas<=2) continue;
      return erro;
    }
    const double dp=e.dp();
    Serial.printf("ZERO janela %u N=%u V=%.5f DP=%.5f\n",boas+1,e.n,e.media,dp);
    if(!isfinite(e.media)||!isfinite(dp)) return "ADC";
    if(boas<4){
      candidatoZero=e.media;
      ruidoZero=dp;
      // A média indica o nível de zero. O desvio padrão indica o ruído dentro da janela.
      if(e.media<1.80 || e.media>2.20) return "FAIXA";
      if(dp==0) return "TRAVADO";
      if(dp>acsSensitivity*LIMITE_RMS_ZERO) return "RUIDO";
      menor=fmin(menor,e.media);
      maior=fmax(maior,e.media);
      if(maior-menor>acsSensitivity*0.050) return "DERIVA";
      // Combina a dispersão interna das janelas com a diferença entre suas médias.
      if(total) variacao+=pow(e.media-soma/total,2)*total*e.n/(total+e.n);
      variacao+=e.m2;
      soma+=e.media*e.n;
      total+=e.n;
      // Cada amostra tem o mesmo peso, mesmo que as janelas tenham tamanhos diferentes.
      if(boas==3){
        candidatoZero=soma/total;
        ruidoZero=sqrt(variacao/total);
        if(ruidoZero>acsSensitivity*LIMITE_RMS_ZERO) return "RUIDO";
      }
    }else{
      const double media=(candidatoZero-e.media)/acsSensitivity;
      // Converte o desvio médio e o ruído em corrente RMS residual.
      const double rms=hypot(media,dp/acsSensitivity);
      Serial.printf("VER media=%.5f A RMS=%.5f A\n",media,rms);
      if(dp==0) return "TRAVADO";
      if(fabs(media)>0.050) return "DERIVA";
      if(rms>LIMITE_RMS_ZERO) return "RMS";
    }
    ++boas;
    enviarTelemetriaLoRaInversorA();
  }
  return nullptr;
}
}

bool calibrarNaPartida(){
  if(pulsosAtivos || falhaPWM || paradaSolicitada) return false;
  usaFixo=false;
  zeroConfirmado=false;
  // A espera nao mede a tensao da ponte. O PWM permanece desabilitado.
  constexpr uint32_t esperaMs=12000UL;
  const uint32_t inicio=millis();
  unsigned anterior=0;
  Serial.println("Inicializacao: espera de 12 s antes de calibrar. PWM desligado.");
  while(livre()){
    const uint32_t decorrido=millis()-inicio;
    if(decorrido>=esperaMs) break;
    const unsigned segundos=(esperaMs-decorrido+999UL)/1000UL;
    if(segundos!=anterior){
      mostrarStatusOLED("Inicializando",String("Calibrar em ")+String(segundos)+" s","PWM desligado");
      anterior=segundos;
    }
    enviarTelemetriaLoRaInversorA();
    delay(20);
  }
  if(!livre()) return false;
  mostrarStatusOLED("Calibrando ACS712","Manter 0 A","PWM desligado");
  if(!intervalo(3000)) return false;
  Estat descarte;
  // Descarta a primeira janela após a estabilização do sensor.
  medir(descarte);
  // Repete a calibração até aprovar o zero ou receber uma ordem de parada ou falha.
  while(livre()){
    ++tentativaZero;
    const char* erro=rodada();
    if(!livre()) break;
    if(!erro){
      acsOffset=candidatoZero;
      dpZero=ruidoZero;
      motivoZero="OK";
      zeroConfirmado=true;
      Serial.printf("AUTO confirmado: %.5f V DP=%.5f V\n",acsOffset,dpZero);
      return true;
    }
    motivoZero=erro;
    Serial.printf("AUTO #%u recusado: %s V=%.5f DP=%.5f\n",tentativaZero,erro,candidatoZero,ruidoZero);
    mostrarStatusOLED(String("AUTO #")+String(tentativaZero),erro,String(candidatoZero,4)+" V");
    if(!intervalo(1200)) break;
  }
  motivoZero="PARADO";
  return false;
}
