// Dispositivo A. A partida automática do PWM depende da calibração e da verificação da corrente residual.
#include <Arduino.h>
#include "parametros.h"
#include "comparar_zero.h"
#include "par_rms.h"
#include "spwm.h"
#include "sensor_de_corrente.h"
#include "sd_logger.h"
#include "medicao.h"
#include "serial_comandos.h"
#include "lora_comunicacao.h"

void setup(){
  // Mantém as saídas em nível baixo durante a inicialização dos periféricos.
  manterSaidasDesligadas();
  Serial.begin(115200);
  delay(1000);
  preAquecendo=false;
  initLoRaInversorA();
  initSD();
  manterSaidasDesligadas();
  analogReadResolution(12);
  analogSetPinAttenuation(currentPin,ADC_11db);
  atualizarParametrosAmostragem();
  // A partida automática depende do zero aceito e da verificação residual posterior.
  zeroConfirmado=calibrarNaPartida();

  if(!zeroConfirmado) return;
  // A contagem para liberar o PWM só começa após validar novas janelas sem pulsos.
  inicioSistema_ms=millis();
  tempoInicioColeta_ms=0;
  mostrarStatusOLED("Validando zero","PWM desligado","Aguarde 4 janelas");
  Serial.println("Validando zero. Partida automatica em 10 s apos validacao. Cancelar com parar.");
}
void loop(){

  verificarFalhasPWM();
  lerSerial();
  // Verifica falhas de PWM antes e depois de processar os comandos recebidos.
  verificarLoRaInversorA();
  verificarFalhasPWM();
  if(!paradaSolicitada && !falhaPWM){
    if(preAquecendo && millis()-inicioPreAquecimento>=tempoPreAquecimento_ms){
      preAquecendo=false;
      iniciarEstabilizacaoNivel();
    }
    // Antes da partida, a coleta mede a corrente residual. Em operação, mede a corrente da carga.
    atualizarColeta();
    verificarPartida();
  }else delay(5);
  // Mesmo com o PWM bloqueado, a IHM pode consultar o estado pela telemetria.
  enviarTelemetriaLoRaInversorA();
}
