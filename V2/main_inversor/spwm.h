#ifndef SPWM_H
#define SPWM_H

// Bibliotecas necessárias para o módulo SPWM
#include <Arduino.h>
#include <math.h>
#include "driver/mcpwm.h"

// Pinos usados para acionar os dois sinais da ponte H
#define PIN_A 17
#define PIN_B 2

// Frequências e índice usados na geração do SPWM
extern float freqPortadora;       // Frequência da portadora PWM
extern float freqSenoide;         // Frequência da senoide de referência
extern float indiceModulacao;     // Controla a amplitude do SPWM

// Parâmetros usados antes de entrar no SPWM normal
extern float dutyPreAquecimento;
extern uint32_t tempoPreAquecimento_ms;

// Quantidade máxima de pontos permitida na tabela senoidal
#define MAX_PONTOS_SENO 512

// Unidade e timer MCPWM usados no ESP32
#define MCPWM_UNIT_USED   MCPWM_UNIT_0
#define MCPWM_TIMER_USED  MCPWM_TIMER_0

// Tabelas usadas para aplicar o SPWM
extern float tabelaDuty[MAX_PONTOS_SENO];              // Duty de cada ponto da senoide
extern bool tabelaSemicicloPositivo[MAX_PONTOS_SENO];  // Define qual saída será acionada

// Variáveis de controle da posição atual na tabela
extern volatile uint16_t pontosSeno;
extern volatile uint16_t indiceSeno;
extern volatile bool atualizarSPWM;

// Timer usado para atualizar o SPWM periodicamente
extern hw_timer_t *timer;

// Controle do estado de pré-aquecimento
extern volatile bool preAquecendo;
extern uint32_t inicioPreAquecimento;

// Desliga as saídas da ponte H
void manterSaidasDesligadas();

// Gera a tabela de duty com base na portadora, senoide e índice de modulação
void gerarTabelaSPWM(float portadora, float senoide, float m);

// Configura o periférico MCPWM do ESP32
void configurarMCPWM();

// Atualiza os parâmetros principais e reinicia a tabela SPWM
void configurarSPWM(
    float novaPortadora,
    float novaSenoide,
    float novoIndice
);

// Interrupção chamada pelo timer para sinalizar atualização do SPWM
void IRAM_ATTR onTimer();

// Aplica o próximo duty da tabela no MCPWM
void aplicarSPWM();

// A calibração, a atividade dos pulsos e o pedido de parada são estados independentes.
extern bool zeroConfirmado, pulsosAtivos, paradaSolicitada;
void bloquearPWM();
extern volatile bool falhaPWM;
// Conta atualizações de duty que a tarefa não conseguiu atender a tempo.
extern volatile uint32_t ticksPerdidos;
bool iniciarRelogioPWM();
bool ajustarPortadora(uint32_t hz);
#endif