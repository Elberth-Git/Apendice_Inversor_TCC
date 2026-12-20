#pragma once
#include "heltec.h"
#include <SPI.h>

// WiFi LoRa 32 V2, SX1276. O microSD permanece no HSPI separado.
namespace RadioV2 {
constexpr int cs=18;
static bool ativo=false;
static uint32_t tentativa=0;
static uint8_t registro(uint8_t endereco, uint8_t valor=0){
  SPI.beginTransaction(SPISettings(4000000,MSBFIRST,SPI_MODE0));
  digitalWrite(cs,LOW);
  SPI.transfer(endereco);
  uint8_t resposta=SPI.transfer(valor);
  digitalWrite(cs,HIGH);
  SPI.endTransaction();
  return resposta;
}
static bool iniciar(){
  tentativa=millis();
  LoRa.setPins(cs,14,26);
  ativo=LoRa.begin(915000000L,true);
  if(!ativo){Serial.println("[LoRa] Sem SX1276. Nova tentativa em 3 s.");return false;}
  // Os dois dispositivos usam os mesmos parâmetros de modulação e correção de erros do rádio.
  LoRa.setTxPower(14, RF_PACONFIG_PASELECT_PABOOST);
  LoRa.setSpreadingFactor(9);
  LoRa.setSignalBandwidth(500000);
  LoRa.setCodingRate4(8);
  LoRa.setPreambleLength(12);
  LoRa.enableCrc();
  LoRa.receive();
  Serial.println("[LoRa] Radio pronto.");
  return true;
}
static void preparar(){
  // Heltec.begin com LoRa habilitado pode travar se o radio nao responder.
  Heltec.begin(true,false,true,true,915000000L);
  SPI.begin(5,19,27,cs);
  iniciar();
}
static void falhou(){
  ativo=false;
  tentativa=millis();
  Serial.println("[LoRa] Falha local. Recuperacao agendada.");
}
static bool enviar(byte origem,const String &texto){
  if(!ativo || texto.length()>253) return false;
  // Confere a identificação do SX1276 antes de gravar a origem e o texto do pacote.
  if(registro(0x42)!=0x12 || !LoRa.beginPacket() ||
     LoRa.write(origem)!=1 || LoRa.print(texto)!=texto.length()){
    falhou();return false;
  }
  // Limpa TxDone anterior. O modo sincrono da biblioteca espera sem limite.
  registro(0x92,0x08);
  if(!LoRa.endPacket(true)){falhou();return false;}
  const uint32_t inicio=millis();
  // Limita a espera por TxDone para evitar bloqueio quando o rádio não responde.
  while(uint32_t(millis()-inicio)<900){
    uint8_t flags=registro(0x12);
    if(flags==0xff) break;
    if(flags&0x08){
      registro(0x92,0x08);
      // Após a transmissão, volta à recepção para ouvir a resposta do outro dispositivo.
      LoRa.receive();
      return true;
    }
    delay(1);
  }
  falhou();
  return false;
}
}
