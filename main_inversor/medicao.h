#ifndef MEDICAO_H
#define MEDICAO_H

#include <Arduino.h>

// =====================================================
// TESTE AUTOMÁTICO DE DUTY
// =====================================================

extern bool modoTesteDuty;

extern float listaDutyTeste[];
extern const uint8_t qtdDutyTeste;

extern uint8_t indiceDutyTeste;

extern const uint16_t janelasPorDuty;
extern uint16_t janelaAtualDuty;

// =====================================================
// ENSAIO OFICIAL DE MODULAÇÃO
// =====================================================

extern bool modoEnsaioModulacao;

extern float listaModulacaoEnsaio[];
extern const uint8_t qtdModulacaoEnsaio;

extern uint8_t indiceModulacaoEnsaio;
extern const uint16_t janelasPorModulacaoEnsaio;
extern uint16_t janelaAtualModulacaoEnsaio;

// =====================================================
// CONSTANTES ELÉTRICAS DO ENSAIO
// =====================================================

extern const float TENSAO_BARRAMENTO_V;

extern const float TENSAO_NOMINAL_CARGA_V;
extern const float POTENCIA_NOMINAL_CARGA_W;
extern const float RESISTENCIA_NOMINAL_CARGA_OHM;

// =====================================================
// CONFIGURAÇÃO DA AMOSTRAGEM
// =====================================================

extern uint32_t intervaloAmostra_us;
extern uint16_t amostrasPorJanela;

// =====================================================
// CONTROLE DA ESTABILIZAÇÃO
// =====================================================

extern const uint16_t tempoEstabilizacaoNivel_ms;
extern bool aguardandoEstabilizacao;
extern uint32_t inicioEstabilizacao_ms;

// =====================================================
// CONTROLE DA COLETA
// =====================================================

extern uint32_t ultimaAmostra_us;

// Acumuladores usados para corrente média e corrente RMS
extern float sumI;
extern float sumI2;

extern uint16_t contadorAmostras;

// Estado da coleta
extern bool coletaAtiva;
extern bool coletaFinalizada;

// Controle dos tempos de coleta
extern uint32_t tempoInicioColeta_ms;
extern uint32_t duracaoColeta_ms;
extern uint32_t inicioSistema_ms;

// =====================================================
// ÚLTIMOS VALORES CALCULADOS
// =====================================================

// Corrente obtida a partir do ACS712
extern float ultimaCorrenteMedia;
extern float ultimaCorrenteRms;

// Tensão estimada pelo controle SPWM: M × Vbarramento
extern float ultimaTensaoEstimadaControle;

// Tensão calculada na carga: IRMS × Rnominal
extern float ultimaTensaoCalculadaCarga;

// Potência estimada pelo controle: VEST × IRMS
extern float ultimaPotenciaEstimadaControle;

// Potência calculada na carga: IRMS² × Rnominal
extern float ultimaPotenciaCalculadaCarga;

// =====================================================
// FUNÇÕES
// =====================================================

// Tensão estimada pelo controle SPWM
float calcularTensaoEstimadaControle();

// Tensão calculada fisicamente na carga
float calcularTensaoCalculadaCarga(float correnteRms);

// Potência estimada pelo controle
float calcularPotenciaEstimadaControle(
  float tensaoEstimadaControle,
  float correnteRms
);

// Potência calculada fisicamente na carga
float calcularPotenciaCalculadaCarga(float correnteRms);

// Atualiza automaticamente os parâmetros de amostragem
void atualizarParametrosAmostragem();

// Limpa os acumuladores da janela RMS
void limparAcumuladoresColeta();

// Inicia o período de estabilização entre mudanças
void iniciarEstabilizacaoNivel();

// Inicia o teste automático de duty
void iniciarModoTesteDuty();

// Inicia o ensaio oficial de modulação
void iniciarEnsaioModulacao();

// Fecha e salva uma janela RMS
void salvarJanelaCSV();

// Executa continuamente a aquisição
void atualizarColeta();

#endif