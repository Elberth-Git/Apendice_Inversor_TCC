#include "alertas.h"

#include "Arduino.h"
#include "spwm.h"
#include "sd_logger.h"
#include "lora_comunicacao.h"

// =====================================================
// TABELA DE REFERÊNCIA DO ENSAIO
// Corrente RMS média esperada para cada modulação
// =====================================================

const float modulacoesRef[] = {
  0.10, 0.20, 0.30, 0.40, 0.50,
  0.60, 0.70, 0.80, 0.90, 1.00
};

const float correnteRmsRef[] = {
  0.140, 0.161, 0.175, 0.209, 0.231,
  0.260, 0.286, 0.311, 0.334, 0.362
};

const uint8_t qtdReferenciasAlerta =
  sizeof(modulacoesRef) / sizeof(modulacoesRef[0]);

// =====================================================
// LIMITES DE ALERTA
// =====================================================

// =====================================================
// LIMITES DE ALERTAconst uint32_t intervaloAmostra_us = 100;
// =====================================================

// Limites ajustados para detectar instabilidades reais sem excesso de alarmes
const float LIM_CORRENTE_ALTA_ATENCAO = 1.20;   // +20%
const float LIM_CORRENTE_ALTA_CRITICO = 1.50;   // +50%

// Corrente abaixo da referência
const float LIM_CORRENTE_BAIXA = 0.60;          // abaixo de 60%

// Variação entre janelas
const float LIM_VARIACAO_ATENCAO = 10.0;        // 10%
const float LIM_VARIACAO_CRITICA = 20.0;        // 20%

// Ignora alertas durante a partida do sistema
const uint32_t TEMPO_INIBICAO_ALERTAS_MS = 20000;

// Evita enviar alerta repetido a cada janela
const uint32_t INTERVALO_MIN_ALERTA_MS = 5000;
static uint32_t ultimoAlerta_ms = 0;

// Filtro de plausibilidade
const float CORRENTE_MAX_PLAUSIVEL_A = 2.00;
const float FATOR_MAX_PLAUSIVEL_REF = 4.00;

static float correnteRmsAnterior = 0.0;
static bool existeCorrenteAnterior = false;

// =====================================================
// MODO TESTE
// =====================================================

const bool MODO_TESTE_ALERTAS = false;

// =====================================================
// BUSCA REFERÊNCIA MAIS PRÓXIMA
// =====================================================

float obterCorrenteReferencia(float modulacao) {
  uint8_t melhorIndice = 0;
  float menorErro = fabs(modulacao - modulacoesRef[0]);

  for (uint8_t i = 1; i < qtdReferenciasAlerta; i++) {
    float erro = fabs(modulacao - modulacoesRef[i]);

    if (erro < menorErro) {
      menorErro = erro;
      melhorIndice = i;
    }
  }

  return correnteRmsRef[melhorIndice];
}

// =====================================================
// REGISTRO E ENVIO DE ALERTA
// =====================================================

void dispararAlerta(
  const char* nivel,
  const char* codigo,
  const char* acao,
  float modulacao,
  float correnteRms,
  float correnteRef,
  float variacaoPct,
  float potenciaMedia
) {

  if (millis() - ultimoAlerta_ms < INTERVALO_MIN_ALERTA_MS) {
    return;
  }

  ultimoAlerta_ms = millis();

  Serial.println();
  Serial.println("========== ALERTA DO INVERSOR ==========");
  Serial.print("Nivel: ");
  Serial.println(nivel);

  Serial.print("Codigo: ");
  Serial.println(codigo);

  Serial.print("Modulacao: ");
  Serial.println(modulacao, 2);

  Serial.print("Irms: ");
  Serial.print(correnteRms, 3);
  Serial.println(" A");

  Serial.print("Irms ref: ");
  Serial.print(correnteRef, 3);
  Serial.println(" A");

  Serial.print("Variacao: ");
  Serial.print(variacaoPct, 1);
  Serial.println(" %");

  Serial.print("Acao: ");
  Serial.println(acao);
  Serial.println("=========================================");
  Serial.println();

  salvarAlertaCSV(
    millis(),
    nivel,
    codigo,
    acao,
    modulacao,
    correnteRms,
    correnteRef,
    variacaoPct,
    potenciaMedia
  );

  enviarAlertaLoRa(
    nivel,
    codigo,
    acao,
    modulacao,
    correnteRms,
    correnteRef,
    variacaoPct,
    potenciaMedia
  );
}

// =====================================================
// AVALIAÇÃO DA JANELA
// Chamar após calcular corrente RMS da janela
// =====================================================

void avaliarAlertasJanela(
  float modulacao,
  float correnteRms,
  float potenciaMedia
) {

  if (millis() < TEMPO_INIBICAO_ALERTAS_MS) {
    correnteRmsAnterior = correnteRms;
    existeCorrenteAnterior = true;
    return;
}

// =====================================================
// MODO TESTE
// =====================================================

if (MODO_TESTE_ALERTAS) {

    dispararAlerta(
        "ATENCAO",
        "TESTE_ALERTA",
        "VALIDAR_SISTEMA",
        modulacao,
        correnteRms,
        obterCorrenteReferencia(modulacao),
        0.0,
        potenciaMedia
    );

    correnteRmsAnterior = correnteRms;
    existeCorrenteAnterior = true;

    return;
}

  float correnteRef = obterCorrenteReferencia(modulacao);

  float variacaoPct = 0.0;

  if (existeCorrenteAnterior && correnteRmsAnterior > 0.001) {
    variacaoPct =
      fabs(correnteRms - correnteRmsAnterior) / correnteRmsAnterior * 100.0;
  }

  if (
    correnteRms > CORRENTE_MAX_PLAUSIVEL_A ||
    correnteRms > correnteRef * FATOR_MAX_PLAUSIVEL_REF
  ) {
    dispararAlerta(
      "ATENCAO",
      "LEITURA_CORRENTE_INVALIDA",
      "DESCARTAR_JANELA",
      modulacao,
      correnteRms,
      correnteRef,
      variacaoPct,
      potenciaMedia
    );

    correnteRmsAnterior = correnteRms;
    existeCorrenteAnterior = true;
    return;
  }

  if (correnteRms > correnteRef * LIM_CORRENTE_ALTA_CRITICO) {
    dispararAlerta(
      "CRITICO",
      "CORRENTE_ALTA_CRITICA",
      "REDUZIR_DUTY",
      modulacao,
      correnteRms,
      correnteRef,
      variacaoPct,
      potenciaMedia
    );
  }

  else if (correnteRms > correnteRef * LIM_CORRENTE_ALTA_ATENCAO) {
    dispararAlerta(
      "ATENCAO",
      "CORRENTE_ALTA",
      "REGISTRAR_E_MONITORAR",
      modulacao,
      correnteRms,
      correnteRef,
      variacaoPct,
      potenciaMedia
    );
  }

  else if (correnteRms < correnteRef * LIM_CORRENTE_BAIXA) {
    dispararAlerta(
      "ATENCAO",
      "CORRENTE_BAIXA",
      "VERIFICAR_CARGA",
      modulacao,
      correnteRms,
      correnteRef,
      variacaoPct,
      potenciaMedia
    );
  }

  else if (existeCorrenteAnterior && variacaoPct > LIM_VARIACAO_CRITICA) {
    dispararAlerta(
      "CRITICO",
      "VARIACAO_CORRENTE_CRITICA",
      "REDUZIR_DUTY",
      modulacao,
      correnteRms,
      correnteRef,
      variacaoPct,
      potenciaMedia
    );
  }

  else if (existeCorrenteAnterior && variacaoPct > LIM_VARIACAO_ATENCAO) {
    dispararAlerta(
      "ATENCAO",
      "VARIACAO_CORRENTE",
      "REGISTRAR_E_MONITORAR",
      modulacao,
      correnteRms,
      correnteRef,
      variacaoPct,
      potenciaMedia
    );
  }

  correnteRmsAnterior = correnteRms;
  existeCorrenteAnterior = true;
}

// =====================================================
// RESET DO HISTÓRICO
// Usar quando iniciar novo ensaio ou trocar de modulação
// =====================================================

void resetarHistoricoAlertas() {
  correnteRmsAnterior = 0.0;
  existeCorrenteAnterior = false;
}

