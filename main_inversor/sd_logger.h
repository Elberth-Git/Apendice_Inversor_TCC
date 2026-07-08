#ifndef SD_LOGGER_H
#define SD_LOGGER_H

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>

bool garantirSDPronto();

// Pinos usados na comunicação SPI com o cartão SD
extern const int chipSelect;
extern const int sckPin;
extern const int misoPin;
extern const int mosiPin;

// Nomes dos arquivos CSV gravados no cartão SD
extern const char* filename;
extern const char* filenameTesteDuty;
extern const char* filenameEnsaioModulacao;

// Objetos e estado de funcionamento do SD
extern SPIClass sdSPI;
extern bool sdOk;

// Inicializa o cartão SD e cria o CSV principal, se necessário
void initSD();

// Cria ou reinicia o arquivo usado no teste automático de duty
void iniciarArquivoTesteDuty();

// Salva uma janela de medições no CSV do teste automático de duty
void salvarJanelaTesteDutyCSV(
  float tensaoEstimadaControle,
  float correnteMedia,
  float correnteRms,
  float tensaoCalculadaCarga,
  float potenciaEstimadaControle,
  float potenciaCalculadaCarga
);

// Cria ou reinicia o arquivo usado no ensaio oficial de modulação
void iniciarArquivoEnsaioModulacao();

// Salva uma janela de medições no CSV do ensaio oficial de modulação
void salvarJanelaEnsaioModulacaoCSV(
  uint8_t etapa,
  float tensaoEstimadaControle,
  float correnteMedia,
  float correnteRms,
  float tensaoCalculadaCarga,
  float potenciaEstimadaControle,
  float potenciaCalculadaCarga
);

// Salva um alerta no CSV de alertas
void salvarAlertaCSV(
  uint32_t tempoMs,
  const char* nivel,
  const char* codigo,
  const char* acao,
  float modulacao,
  float correnteRms,
  float correnteRef,
  float variacaoPct,
  float potenciaMedia
);

#endif