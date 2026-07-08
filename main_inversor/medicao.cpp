#include "medicao.h"

#include "spwm.h"
#include "sensor_de_corrente.h"
#include "sd_logger.h"
#include "alertas.h"

// =====================================================
// CONTROLE DO ENSAIO OFICIAL DE MODULAÇÃO
// =====================================================

bool modoEnsaioModulacao = false;

float listaModulacaoEnsaio[] = {
  0.10, 0.20, 0.30, 0.40, 0.50,
  0.60, 0.70, 0.80, 0.90, 1.00
};

const uint8_t qtdModulacaoEnsaio =
  sizeof(listaModulacaoEnsaio) / sizeof(listaModulacaoEnsaio[0]);

uint8_t indiceModulacaoEnsaio = 0;

// 20 janelas de 250 ms = 5 s por modulação
const uint16_t janelasPorModulacaoEnsaio = 20;
uint16_t janelaAtualModulacaoEnsaio = 0;

// =====================================================
// CONTROLE DO TESTE AUTOMÁTICO DE DUTY
// =====================================================

bool modoTesteDuty = false;

float listaDutyTeste[] = {0.10, 0.20, 0.30, 0.50, 0.80, 1.00};

const uint8_t qtdDutyTeste =
  sizeof(listaDutyTeste) / sizeof(listaDutyTeste[0]);

uint8_t indiceDutyTeste = 0;

const uint16_t janelasPorDuty = 8;
uint16_t janelaAtualDuty = 0;

// =====================================================
// CONSTANTES ELÉTRICAS DO ENSAIO
// =====================================================

// Barramento CC do inversor
const float TENSAO_BARRAMENTO_V = 12.0f;

// Carga utilizada nos ensaios: lâmpada incandescente 12 V / 21 W
const float TENSAO_NOMINAL_CARGA_V = 12.0f;
const float POTENCIA_NOMINAL_CARGA_W = 21.0f;

// Resistência nominal adotada da lâmpada
const float RESISTENCIA_NOMINAL_CARGA_OHM =
  (TENSAO_NOMINAL_CARGA_V * TENSAO_NOMINAL_CARGA_V) /
  POTENCIA_NOMINAL_CARGA_W;

// Tensão estimada pelo controle SPWM
float calcularTensaoEstimadaControle() {
  return TENSAO_BARRAMENTO_V * indiceModulacao;
}

// =====================================================
// IMPLEMENTAÇÃO FUTURA
//
// Quando a leitura da tensão real for habilitada:
//
// tensaoSaidaMedida = lerTensaoSaida();
//
// VREAL = tensaoSaidaMedida;
//
// =====================================================

// Tensão calculada fisicamente na carga pela Lei de Ohm
float calcularTensaoCalculadaCarga(float correnteRms) {
  return correnteRms * RESISTENCIA_NOMINAL_CARGA_OHM;
}

// Potência estimada pelo controle
float calcularPotenciaEstimadaControle(float tensaoEstimadaControle, float correnteRms) {
  return tensaoEstimadaControle * correnteRms;
}

// Potência calculada fisicamente na carga
float calcularPotenciaCalculadaCarga(float correnteRms) {
  return correnteRms * correnteRms * RESISTENCIA_NOMINAL_CARGA_OHM;
}

// =====================================================
// CONFIGURAÇÃO DINÂMICA DA AMOSTRAGEM DO ACS712
// =====================================================

const uint8_t FATOR_AMOSTRAGEM_PORTADORA = 10;
const uint16_t tempoJanelaRms_ms = 250;

uint32_t intervaloAmostra_us = 100;
uint16_t amostrasPorJanela = 2500;

// 1 s de estabilização antes de salvar janelas após cada troca
const uint16_t tempoEstabilizacaoNivel_ms = 1000;
bool aguardandoEstabilizacao = false;
uint32_t inicioEstabilizacao_ms = 0;

void atualizarParametrosAmostragem() {
  float taxaAmostragem = freqPortadora * FATOR_AMOSTRAGEM_PORTADORA;

  intervaloAmostra_us =
    (uint32_t)(1000000.0f / taxaAmostragem);

  if (intervaloAmostra_us < 1) {
    intervaloAmostra_us = 1;
  }

  amostrasPorJanela =
    (tempoJanelaRms_ms * 1000UL) / intervaloAmostra_us;

  if (amostrasPorJanela < 100) {
    amostrasPorJanela = 100;
  }

  Serial.println();
  Serial.println("=================================");
  Serial.println("AMOSTRAGEM ACS712");
  Serial.println("=================================");

  Serial.print("Portadora........: ");
  Serial.print(freqPortadora);
  Serial.println(" Hz");

  Serial.print("Taxa amostragem..: ");
  Serial.print((uint32_t)taxaAmostragem);
  Serial.println(" amostras/s");

  Serial.print("Intervalo........: ");
  Serial.print(intervaloAmostra_us);
  Serial.println(" us");

  Serial.print("Janela RMS.......: ");
  Serial.print(tempoJanelaRms_ms);
  Serial.println(" ms");

  Serial.print("Amostras/janela..: ");
  Serial.println(amostrasPorJanela);

  Serial.println("=================================");
}

// =====================================================
// VARIÁVEIS DA COLETA
// =====================================================

uint32_t ultimaAmostra_us = 0;

float sumI = 0.0f;
float sumI2 = 0.0f;

uint16_t contadorAmostras = 0;

float ultimaCorrenteMedia = 0.0f;
float ultimaCorrenteRms = 0.0f;

float ultimaTensaoEstimadaControle = 0.0f;
float ultimaTensaoCalculadaCarga = 0.0f;

float ultimaPotenciaEstimadaControle = 0.0f;
float ultimaPotenciaCalculadaCarga = 0.0f;

bool coletaAtiva = false;
bool coletaFinalizada = false;

uint32_t tempoInicioColeta_ms = 10000;
uint32_t duracaoColeta_ms = 600000;
uint32_t inicioSistema_ms = 0;

// =====================================================
// FUNÇÕES AUXILIARES
// =====================================================

void limparAcumuladoresColeta() {
  sumI = 0.0f;
  sumI2 = 0.0f;
  contadorAmostras = 0;
}

void iniciarEstabilizacaoNivel() {
  aguardandoEstabilizacao = true;
  inicioEstabilizacao_ms = millis();
  ultimaAmostra_us = micros();
  limparAcumuladoresColeta();

  Serial.println();
  Serial.print("Estabilizando nivel por ");
  Serial.print(tempoEstabilizacaoNivel_ms);
  Serial.println(" ms...");
}

// =====================================================
// TESTE AUTOMÁTICO DE DUTY
// =====================================================

void iniciarModoTesteDuty() {
  if (!sdOk) {
    Serial.println("Nao foi possivel iniciar teste: SD indisponivel.");
    return;
  }

  atualizarParametrosAmostragem();

  modoTesteDuty = true;
  modoEnsaioModulacao = false;

  resetarHistoricoAlertas();

  indiceDutyTeste = 0;
  janelaAtualDuty = 0;

  coletaAtiva = true;
  coletaFinalizada = false;

  inicioSistema_ms = millis();
  ultimaAmostra_us = micros();

  duracaoColeta_ms =
    (uint32_t)qtdDutyTeste * janelasPorDuty * tempoJanelaRms_ms;

  tempoInicioColeta_ms = 0;

  limparAcumuladoresColeta();

  indiceModulacao = listaDutyTeste[indiceDutyTeste];
  gerarTabelaSPWM(freqPortadora, freqSenoide, indiceModulacao);

  iniciarEstabilizacaoNivel();

  iniciarArquivoTesteDuty();

  Serial.println();
  Serial.println("=================================");
  Serial.println("MODO TESTE DE DUTY INICIADO");
  Serial.println("=================================");
  Serial.println("Duties testados:");
  Serial.println("0.10, 0.20, 0.30, 0.50, 0.80, 1.00");

  Serial.print("Janelas por duty: ");
  Serial.println(janelasPorDuty);

  Serial.print("Duracao total estimada: ");
  Serial.print(duracaoColeta_ms / 1000.0);
  Serial.println(" s + estabilizacoes");

  Serial.print("Duty atual: ");
  Serial.println(indiceModulacao, 2);
  Serial.println();
}

// =====================================================
// ENSAIO OFICIAL DE MODULAÇÃO
// =====================================================

void iniciarEnsaioModulacao() {
  if (!garantirSDPronto()) {
    Serial.println("Nao foi possivel iniciar ensaio: SD indisponivel.");
    return;
  }

  atualizarParametrosAmostragem();

  modoEnsaioModulacao = true;
  modoTesteDuty = false;

  indiceModulacaoEnsaio = 0;
  janelaAtualModulacaoEnsaio = 0;

  coletaAtiva = true;
  coletaFinalizada = false;

  inicioSistema_ms = millis();
  ultimaAmostra_us = micros();

  tempoInicioColeta_ms = 0;

  duracaoColeta_ms =
    (uint32_t)qtdModulacaoEnsaio *
    (tempoEstabilizacaoNivel_ms + (janelasPorModulacaoEnsaio * tempoJanelaRms_ms));

  limparAcumuladoresColeta();

  indiceModulacao = listaModulacaoEnsaio[indiceModulacaoEnsaio];
  gerarTabelaSPWM(freqPortadora, freqSenoide, indiceModulacao);

  iniciarEstabilizacaoNivel();

  iniciarArquivoEnsaioModulacao();

  Serial.println();
  Serial.println("=========================================");
  Serial.println("ENSAIO DE MODULACAO INICIADO");
  Serial.println("=========================================");
  Serial.println("Arquivo: /ensaio_modulacao.csv");
  Serial.println("Modulacoes testadas:");
  Serial.println("0.10, 0.20, 0.30, 0.40, 0.50, 0.60, 0.70, 0.80, 0.90, 1.00");

  Serial.print("Estabilizacao por nivel: ");
  Serial.print(tempoEstabilizacaoNivel_ms);
  Serial.println(" ms");

  Serial.print("Janelas por modulacao: ");
  Serial.println(janelasPorModulacaoEnsaio);

  Serial.print("Tempo de coleta por modulacao: ");
  Serial.print((janelasPorModulacaoEnsaio * tempoJanelaRms_ms) / 1000.0);
  Serial.println(" s");

  Serial.print("Duracao total estimada: ");
  Serial.print(duracaoColeta_ms / 1000.0);
  Serial.println(" s");

  Serial.print("Modulacao atual: ");
  Serial.println(indiceModulacao, 2);
  Serial.println();
}

// =====================================================
// FECHA JANELA RMS E SALVA CSV
// =====================================================

void salvarJanelaCSV() {
  if (contadorAmostras == 0) return;

  float currentMean = sumI / contadorAmostras;
  float currentRms = sqrt(sumI2 / contadorAmostras);

  float tensaoEstimadaControle =
    calcularTensaoEstimadaControle();


  float tensaoCalculadaCarga =
    calcularTensaoCalculadaCarga(currentRms);

  float potenciaEstimadaControle =
    calcularPotenciaEstimadaControle(
      tensaoEstimadaControle,
      currentRms
    );

  float potenciaCalculadaCarga =
    calcularPotenciaCalculadaCarga(currentRms);

  ultimaCorrenteMedia = currentMean;
  ultimaCorrenteRms = currentRms;

  ultimaTensaoEstimadaControle = tensaoEstimadaControle;
  ultimaTensaoCalculadaCarga = tensaoCalculadaCarga;

  ultimaPotenciaEstimadaControle = potenciaEstimadaControle;
  ultimaPotenciaCalculadaCarga = potenciaCalculadaCarga;

  /*avaliarAlertasJanela(
    indiceModulacao,
    currentRms,
    powerMean
  );*/

  if (modoEnsaioModulacao) {
    salvarJanelaEnsaioModulacaoCSV(
    indiceModulacaoEnsaio + 1,
    tensaoEstimadaControle,
    currentMean,
    currentRms,
    tensaoCalculadaCarga,
    potenciaEstimadaControle,
    potenciaCalculadaCarga
  );

    janelaAtualModulacaoEnsaio++;

    Serial.print("[ENSAIO MODULACAO ");
    Serial.print(indiceModulacaoEnsaio + 1);
    Serial.print("/");
    Serial.print(qtdModulacaoEnsaio);
    Serial.print("] M=");
    Serial.print(indiceModulacao, 2);
    Serial.print(" | janela ");
    Serial.print(janelaAtualModulacaoEnsaio);
    Serial.print("/");
    Serial.print(janelasPorModulacaoEnsaio);
    Serial.print(" | Irms=");
    Serial.print(currentRms, 3);
    Serial.print(" A | P=");
    Serial.print(potenciaCalculadaCarga, 3);
    Serial.println(" W");

    if (janelaAtualModulacaoEnsaio >= janelasPorModulacaoEnsaio) {
      janelaAtualModulacaoEnsaio = 0;
      indiceModulacaoEnsaio++;

      if (indiceModulacaoEnsaio >= qtdModulacaoEnsaio) {
        modoEnsaioModulacao = false;
        coletaAtiva = false;
        coletaFinalizada = true;
        aguardandoEstabilizacao = false;

        Serial.println();
        Serial.println("=========================================");
        Serial.println("ENSAIO DE MODULACAO FINALIZADO");
        Serial.println("Arquivo salvo em /ensaio_modulacao.csv");
        Serial.println("=========================================");
        Serial.println();
      } else {
        indiceModulacao = listaModulacaoEnsaio[indiceModulacaoEnsaio];
        gerarTabelaSPWM(freqPortadora, freqSenoide, indiceModulacao);

        Serial.println();
        Serial.print("Mudando para modulacao: ");
        Serial.println(indiceModulacao, 2);

        iniciarEstabilizacaoNivel();
      }
    }
  }

  else if (modoTesteDuty) {
    salvarJanelaTesteDutyCSV(
      tensaoEstimadaControle,
      currentMean,
      currentRms,
      tensaoCalculadaCarga,
      potenciaEstimadaControle,
      potenciaCalculadaCarga
  );

    janelaAtualDuty++;

    Serial.print("[");
    Serial.print(indiceDutyTeste + 1);
    Serial.print("/");
    Serial.print(qtdDutyTeste);
    Serial.print("] Duty=");
    Serial.print(indiceModulacao, 2);
    Serial.print(" | janela ");
    Serial.print(janelaAtualDuty);
    Serial.print("/");
    Serial.print(janelasPorDuty);
    Serial.print(" | Irms=");
    Serial.print(currentRms, 3);
    Serial.print(" A | Vcarga=");
    Serial.print(tensaoCalculadaCarga, 2);
    Serial.print(" V | Pcarga=");
    Serial.print(potenciaCalculadaCarga, 3);
    Serial.println(" W");

    if (janelaAtualDuty >= janelasPorDuty) {
      janelaAtualDuty = 0;
      indiceDutyTeste++;

      if (indiceDutyTeste >= qtdDutyTeste) {
        modoTesteDuty = false;
        coletaAtiva = false;
        coletaFinalizada = true;
        aguardandoEstabilizacao = false;

        Serial.println();
        Serial.println("=================================");
        Serial.println("MODO TESTE DE DUTY FINALIZADO");
        Serial.println("Arquivo salvo em /Teste_Duty.csv");
        Serial.println("=================================");
        Serial.println();
      } else {
        indiceModulacao = listaDutyTeste[indiceDutyTeste];
        gerarTabelaSPWM(freqPortadora, freqSenoide, indiceModulacao);

        Serial.println();
        Serial.print("Mudando para duty: ");
        Serial.println(indiceModulacao, 2);

        iniciarEstabilizacaoNivel();
      }
    }
  }

  else {
    if (sdOk) {
      File file = SD.open(filename, FILE_APPEND);

      if (file) {
        file.print(millis());
        file.print(",");
        file.print(indiceModulacao, 4);
        file.print(",");
        file.print(tensaoEstimadaControle, 4);
        file.print(",");

        file.print(currentMean, 4);
        file.print(",");

        file.print(currentRms, 4);
        file.print(",");

        file.print(tensaoCalculadaCarga, 4);
        file.print(",");

        file.print(potenciaEstimadaControle, 4);
        file.print(",");

        file.println(potenciaCalculadaCarga, 4);
      } else {
        Serial.println("Erro ao abrir CSV.");
      }
    } else {
      Serial.println("SD indisponivel. Janela nao salva.");
    }
  }

  Serial.println("[OK] Nova janela RMS calculada.");

  limparAcumuladoresColeta();
}

// =====================================================
// COLETA CONTÍNUA
// =====================================================

void atualizarColeta() {


  // =====================================================
  // IMPLEMENTAÇÃO FUTURA - TENSÃO REAL DA SAÍDA
  // =====================================================
  //
  // Quando o circuito de medição da tensão estiver finalizado,
  // habilitar a linha abaixo para utilizar a leitura do GPIO38.
  //
  // tensaoSaidaMedida = lerTensaoSaida();
  //
  // A partir desse ponto será possível:
  //
  // • Enviar VREAL via LoRa.
  // • Comparar VEST × VREAL.
  // • Calcular erro da tensão estimada.
  // • Calcular potência utilizando tensão medida.
  // • Implementar detecção de subtensão/sobretensão.
  //
  // =====================================================

  uint32_t agora_ms = millis();

  if (!coletaAtiva &&
      !coletaFinalizada &&
      agora_ms - inicioSistema_ms >= tempoInicioColeta_ms) {
    coletaAtiva = true;
    Serial.println("Coleta iniciada.");
  }

  if (
    coletaAtiva &&
    !modoEnsaioModulacao &&
    !modoTesteDuty &&
    agora_ms - inicioSistema_ms >= tempoInicioColeta_ms + duracaoColeta_ms
  ) {
    coletaAtiva = false;
    coletaFinalizada = true;
    salvarJanelaCSV();
    Serial.println("Coleta finalizada.");
    return;
  }

  if (!coletaAtiva) return;

  if (aguardandoEstabilizacao) {
    if (millis() - inicioEstabilizacao_ms < tempoEstabilizacaoNivel_ms) {
      return;
    }

    aguardandoEstabilizacao = false;
    limparAcumuladoresColeta();
    ultimaAmostra_us = micros();

    Serial.println("Estabilizacao finalizada. Coleta RMS iniciada.");
  }

  uint32_t agora_us = micros();

  if (agora_us - ultimaAmostra_us >= intervaloAmostra_us) {
    ultimaAmostra_us = agora_us;

    int adcCorrente = analogRead(currentPin);
    float vCorrenteGPIO = adcToVoltage(adcCorrente);
    float vAcs = vCorrenteGPIO / acsDividerFactor;

    float correnteInstantanea = (acsOffset - vAcs) / acsSensitivity;

    if (fabs(correnteInstantanea) < 0.05f) {
      correnteInstantanea = 0.0f;
    }

    static float correnteFiltrada = 0.0f;
    const float alphaCorrente = 0.15f;

    correnteFiltrada += alphaCorrente *
                        (correnteInstantanea - correnteFiltrada);


    static uint32_t ultimoPrint = 0;

    if (millis() - ultimoPrint >= 1000) {
      ultimoPrint = millis();

      Serial.println();
      Serial.println();
      Serial.println("--------------------------------------------------------");
      Serial.println("INVERSOR SPWM");
      Serial.println("Dados principais: ultima janela RMS");
      Serial.println("--------------------------------------------------------");

      Serial.print("M      = ");
      Serial.print(indiceModulacao, 2);
      Serial.print("          FP    = ");
      Serial.print(freqPortadora, 0);
      Serial.println(" Hz");

      Serial.print("VEST   = ");
      Serial.print(ultimaTensaoEstimadaControle, 2);
      Serial.print(" V        IRMS  = ");
      Serial.print(ultimaCorrenteRms, 2);
      Serial.println(" A");

      Serial.print("VCARGA = ");
      Serial.print(ultimaTensaoCalculadaCarga, 2);
      Serial.print(" V        PCARGA = ");
      Serial.print(ultimaPotenciaCalculadaCarga, 2);
      Serial.println(" W");

      Serial.println();
      Serial.println("Diagnostico instantaneo do sensor:");

      Serial.print("ADC    = ");
      Serial.println(adcCorrente);

      Serial.print("GPIO39 = ");
      Serial.print(vCorrenteGPIO, 3);
      Serial.println(" V");

      Serial.print("VACS   = ");
      Serial.print(vAcs, 3);
      Serial.println(" V");

      Serial.print("IACS   = ");
      Serial.print(fabs(correnteFiltrada), 3);
      Serial.println(" A (filtrada - diagnostico)");

      Serial.println();

      Serial.print("LoRa   = OK");
      Serial.print("            SD    = ");
      Serial.println(sdOk ? "OK" : "OFF");

      Serial.println("--------------------------------------------------------");
    }

    sumI += correnteInstantanea;
    sumI2 += correnteInstantanea * correnteInstantanea; 

    contadorAmostras++;

    if (contadorAmostras >= amostrasPorJanela) {
      salvarJanelaCSV();
    }
  }
}