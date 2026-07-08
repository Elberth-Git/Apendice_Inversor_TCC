#ifndef ALERTAS_H
#define ALERTAS_H

#include <Arduino.h>

// Busca a corrente RMS esperada para a modulação atual
float obterCorrenteReferencia(float modulacao);

// Analisa a última janela de amostras e verifica se existe alerta
void avaliarAlertasJanela(
  float modulacao,
  float correnteRms,
  float potenciaMedia
);

// Limpa o histórico usado para calcular variação entre janelas
void resetarHistoricoAlertas();

#endif