// Registra medições e ensaios no cartão microSD.
#include "sd_logger.h"
#include "lora_comunicacao.h"
#include "spwm.h"

// Pinos usados pelo barramento SPI do cartão SD
const int chipSelect = 13;
const int sckPin     = 23;
const int misoPin    = 32;
const int mosiPin    = 33;

// Arquivos CSV usados para salvar os dados
const char* filename = "/Integrado_V2.csv";
const char* filenameTesteDuty = "/Teste_Duty.csv";
const char* filenameEnsaioModulacao = "/ensaio_modulacao.csv";

// Objeto SPI dedicado ao SD e indicador de funcionamento
SPIClass sdSPI(HSPI);
bool sdOk = false;

// Uma tentativa inclui montagem, escrita de teste e abertura do CSV principal.
static bool prepararCartao(const String &passo, String &erro) {
  mostrarStatusOLED("microSD", passo, "Montando...");
  if (!SD.begin(chipSelect, sdSPI)) {
    erro = "Falha na montagem";
    return false;
  }
  mostrarStatusOLED("microSD", passo, "Testando escrita...");
  File teste = SD.open("/BOOT.CSV", FILE_WRITE);
  // O cartão pode montar mesmo quando a abertura do arquivo de teste falha.
  if (!teste) {
    erro = "Falha: abrir BOOT.CSV";
    return false;
  }
  const char texto[] = "teste boot";
  size_t bytes = teste.println(texto);
  teste.flush();
  bool ok = bytes >= sizeof(texto)-1 && !teste.getWriteError();
  teste.close();
  if (!ok) {
    erro = "Falha na escrita";
    return false;
  }

  // Abrir sem truncar os dados de ensaios anteriores.
  File file = SD.open(filename, FILE_APPEND);
  if (!file) {
    erro = "Falha: abrir CSV";
    return false;
  }
  // Escreve o cabeçalho apenas ao criar um registro vazio.
  if (file.size() == 0) {
    const char cabecalho[] =
      "tempo_ms,janela,modo,M,fp_hz,vest_v,zero_fixo_v,zero_usado_v,dp_zero_v,"
      "i_fixo_a,v_fixo_v,p_fixo_w,i_usado_a,v_usado_v,p_usado_w,n,fs_hz,gap_us,valida,cal";
    bytes = file.println(cabecalho);
    file.flush();
    ok = bytes >= sizeof(cabecalho)-1 && !file.getWriteError();
  }
  file.close();
  if (!ok) erro = "Falha no cabecalho";
  return ok;
}

void initSD() {
  pinMode(chipSelect, OUTPUT);
  digitalWrite(chipSelect, HIGH);
  sdSPI.begin(sckPin, misoPin, mosiPin, chipSelect);
  sdOk = false;
  mostrarStatusOLED("microSD", "Inicializando...", "Aguarde");
  delay(500);
  const int tentativasMax = 15;
  String erro;
  for (int tentativa=1; tentativa<=tentativasMax; ++tentativa) {
    String passo = String("Tentativa ") + String(tentativa) + "/" + String(tentativasMax);
    Serial.println("[SD] " + passo);
    // Mantém a IHM informada enquanto o cartão ainda está em inicialização.
    enviarTelemetriaLoRaInversorA();
    if (prepararCartao(passo, erro)) {
      sdOk = true;
      Serial.println("[SD] Montagem, teste de escrita e abertura do CSV OK.");
      mostrarStatusOLED("microSD: OK", passo, "Escrita OK");
      return;
    }
    Serial.println("[SD] " + erro);
    // Libera a montagem anterior antes de uma nova tentativa.
    SD.end();
    digitalWrite(chipSelect, HIGH);
    mostrarStatusOLED("microSD", passo, erro);
    if (tentativa < tentativasMax) delay(1000);
  }
  mostrarStatusOLED("microSD: OFF", erro, "Sem registro CSV");
  Serial.println("[SD] Indisponivel. Medicao continua sem CSV.");
}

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

  // Um novo ensaio de modulação substitui o arquivo do ensaio anterior.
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
