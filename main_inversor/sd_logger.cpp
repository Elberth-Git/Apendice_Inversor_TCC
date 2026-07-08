#include "sd_logger.h"
#include "spwm.h"

void iniciarArquivoAlertas();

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

// Pinos usados pelo barramento SPI do cartão SD
const int chipSelect = 13;
const int sckPin     = 23;
const int misoPin    = 32;
const int mosiPin    = 33;

// Arquivos CSV usados para salvar os dados
const char* filename = "/Coleta_Teste_1.csv";
const char* filenameTesteDuty = "/Teste_Duty.csv";
const char* filenameEnsaioModulacao = "/ensaio_modulacao.csv";

// NOVO Alertas
const char* filenameAlertas = "/alertas.csv";

// Objeto SPI dedicado ao SD e indicador de funcionamento
SPIClass sdSPI(HSPI);
bool sdOk = false;

// Inicializa o cartão SD e cria o arquivo principal, se ele ainda não existir
void initSD() {

  pinMode(chipSelect, OUTPUT);
  digitalWrite(chipSelect, HIGH);

  sdSPI.begin(sckPin, misoPin, mosiPin, chipSelect);

  //delay(500);   // aguarda o cartão estabilizar

  const int tentativasMax = 15;

  for (int tentativa = 1; tentativa <= tentativasMax; tentativa++) {

    Serial.print("Tentando iniciar SD... tentativa ");
    Serial.print(tentativa);
    Serial.print("/");
    Serial.println(tentativasMax);

    if (SD.begin(chipSelect, sdSPI)) {
      sdOk = true;
      Serial.println("SD iniciado com sucesso.");
      File teste = SD.open("/BOOT.CSV", FILE_WRITE);

    if (teste) {
      teste.println("teste boot");
      teste.close();
      Serial.println("Teste de escrita no boot: OK.");
    } else {
      Serial.println("Teste de escrita no boot: FALHOU.");
      sdOk = false;
      return;
    }
      break;
    }

    sdOk = false;
    Serial.println("Falha ao iniciar SD. Tentando novamente...");
    delay(1000);
  }

  if (!sdOk) {
    Serial.println("SD indisponivel. Sistema continua sem gravar CSV.");
    return;
  }

  if (!SD.exists(filename)) {
    File file = SD.open(filename, FILE_WRITE);

    if (file) {
      file.println(
        "tempo_ms,indice_modulacao,"
        "tensao_estimada_controle_v,"
        "corrente_media_a,corrente_rms_a,"
        "tensao_calculada_carga_v,"
        "potencia_estimada_controle_w,"
        "potencia_calculada_carga_w"
);
      file.close();
      Serial.println("Arquivo principal criado.");
    } else {
      Serial.println("Falha ao criar CSV principal.");
      sdOk = false;
    }
  }

  iniciarArquivoAlertas();

}



// Cria um novo arquivo para o teste automático de duty
void iniciarArquivoTesteDuty() {

  if (!garantirSDPronto()) {
    Serial.println("SD indisponivel. Teste de duty nao sera gravado.");
    return;
  }

  if (SD.exists(filenameTesteDuty)) {
    SD.remove(filenameTesteDuty);
  }

  File file = SD.open(filenameTesteDuty, FILE_WRITE);

  if (file) {
    file.println(
    "tempo_ms,duty,indice_modulacao,"
    "tensao_estimada_controle_v,"
    "corrente_media_a,corrente_rms_a,"
    "tensao_calculada_carga_v,"
    "potencia_estimada_controle_w,"
    "potencia_calculada_carga_w"
);
    file.close();

    Serial.println("Arquivo Teste_Duty.csv criado.");
  }
  else {
    Serial.println("Falha ao criar Teste_Duty.csv.");
  }
}

// Salva uma janela de medições no CSV do teste automático de duty
void salvarJanelaTesteDutyCSV(
  float tensaoEstimadaControle,
  float correnteMedia,
  float correnteRms,
  float tensaoCalculadaCarga,
  float potenciaEstimadaControle,
  float potenciaCalculadaCarga
) { 

  if (!garantirSDPronto()) return;

  File file = SD.open(filenameTesteDuty, FILE_APPEND);

  if (file) {
    file.print(millis());
    file.print(",");

    file.print(indiceModulacao, 4); // duty
    file.print(",");

    file.print(indiceModulacao, 4); // indice_modulacao
    file.print(",");

    file.print(tensaoEstimadaControle, 4);
    file.print(",");

    file.print(correnteMedia, 4);
    file.print(",");

    file.print(correnteRms, 4);
    file.print(",");

    file.print(tensaoCalculadaCarga, 4);
    file.print(",");

    file.print(potenciaEstimadaControle, 4);
    file.print(",");

    file.println(potenciaCalculadaCarga, 4);

    file.close();
  } 
  else {
    Serial.println("Erro ao abrir Teste_Duty.csv.");
  }
}

void iniciarArquivoEnsaioModulacao() {

  Serial.println("================================");
  Serial.println("TESTE DE CRIACAO DE ARQUIVO SD");
  Serial.println("================================");

  if (!garantirSDPronto()) {
    Serial.println("SD OFF");
    return;
  }

  Serial.println("SD OK");

  Serial.println("Tentando criar /TESTE.CSV...");
  File teste = SD.open("/TESTE.CSV", FILE_WRITE);

  if (teste) {
    teste.println("teste");
    teste.close();
    Serial.println("/TESTE.CSV criado com sucesso.");
  } else {
    Serial.println("ERRO ao criar /TESTE.CSV.");
  }

  Serial.print("Tentando criar: ");
  Serial.println(filenameEnsaioModulacao);

  if (SD.exists(filenameEnsaioModulacao)) {
    Serial.println("Arquivo antigo encontrado. Removendo...");
    SD.remove(filenameEnsaioModulacao);
  }

  File file = SD.open(filenameEnsaioModulacao, FILE_WRITE);

  if (!file) {
    Serial.println("ERRO ao criar arquivo do ensaio.");
    return;
  }

  file.println(
    "tempo_ms,etapa,indice_modulacao,freq_portadora_hz,"
    "tensao_estimada_controle_v,"
    "corrente_media_a,corrente_rms_a,"
    "tensao_calculada_carga_v,"
    "potencia_estimada_controle_w,"
    "potencia_calculada_carga_w,"
    "estado"
);

  file.close();

  Serial.println("Arquivo do ensaio criado com sucesso.");
}

void salvarJanelaEnsaioModulacaoCSV(
  uint8_t etapa,
  float tensaoEstimadaControle,
  float correnteMedia,
  float correnteRms,
  float tensaoCalculadaCarga,
  float potenciaEstimadaControle,
  float potenciaCalculadaCarga
) {

  if (!garantirSDPronto()) return;

  File file = SD.open(filenameEnsaioModulacao, FILE_APPEND);

  if (file) {
    file.print(millis());
    file.print(",");

    file.print(etapa);
    file.print(",");

    file.print(indiceModulacao, 4);
    file.print(",");

    file.print(freqPortadora, 0);
    file.print(",");

    file.print(tensaoEstimadaControle, 4);
    file.print(",");

    file.print(correnteMedia, 4);
    file.print(",");

    file.print(correnteRms, 4);
    file.print(",");

    file.print(tensaoCalculadaCarga, 4);
    file.print(",");

    file.print(potenciaEstimadaControle, 4);
    file.print(",");

    file.print(potenciaCalculadaCarga, 4);
    file.print(",");

    file.println(preAquecendo ? "PRE" : "RUN");

    file.close();
  } 
  else {
    Serial.println("Erro ao abrir ensaio_modulacao.csv.");
  }
}

bool garantirSDPronto() {

  File teste = SD.open("/sd_check.tmp", FILE_WRITE);

  if (teste) {
    teste.println("ok");
    teste.close();
    SD.remove("/sd_check.tmp");
    sdOk = true;
    return true;
  }

  Serial.println("[SD] Escrita falhou. Tentando reinicializar...");

  sdOk = false;

  pinMode(chipSelect, OUTPUT);
  digitalWrite(chipSelect, HIGH);

  sdSPI.begin(sckPin, misoPin, mosiPin, chipSelect);

  delay(300);

  const int tentativas = 5;

  for (int i = 1; i <= tentativas; i++) {
    Serial.print("[SD] Reinit tentativa ");
    Serial.print(i);
    Serial.print("/");
    Serial.println(tentativas);

    if (SD.begin(chipSelect, sdSPI)) {
      File teste2 = SD.open("/sd_check.tmp", FILE_WRITE);

      if (teste2) {
        teste2.println("ok");
        teste2.close();
        SD.remove("/sd_check.tmp");

        sdOk = true;
        Serial.println("[SD] Reinicializado e escrita OK.");
        return true;
      }
    }

    delay(500);
  }

  sdOk = false;
  Serial.println("[SD] Falha definitiva de escrita.");
  return false;
}

void iniciarArquivoAlertas() {
  if (!sdOk) return;

  if (!SD.exists(filenameAlertas)) {
    File file = SD.open(filenameAlertas, FILE_WRITE);

    if (file) {
      file.println(
        "tempo_ms,nivel,codigo,acao,modulacao,"
        "corrente_rms,corrente_ref,variacao_pct,potencia_media"
      );
      file.close();

      Serial.println("Arquivo /alertas.csv criado.");
    } else {
      Serial.println("Erro ao criar /alertas.csv.");
    }
  }
}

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
) {
  if (!sdOk) {
    Serial.println("SD indisponivel. Alerta nao salvo.");
    return;
  }

  File file = SD.open(filenameAlertas, FILE_APPEND);

  if (file) {
    file.print(tempoMs);
    file.print(",");
    file.print(nivel);
    file.print(",");
    file.print(codigo);
    file.print(",");
    file.print(acao);
    file.print(",");
    file.print(modulacao, 4);
    file.print(",");
    file.print(correnteRms, 4);
    file.print(",");
    file.print(correnteRef, 4);
    file.print(",");
    file.print(variacaoPct, 2);
    file.print(",");
    file.println(potenciaMedia, 4);

    file.close();
  } else {
    Serial.println("Erro ao abrir /alertas.csv.");
  }
}