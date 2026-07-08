#include "spwm.h"

// Parâmetros principais do SPWM
float freqPortadora = 1200.0;      // Frequência do PWM
float freqSenoide = 60.0;          // Frequência da senoide desejada
float indiceModulacao = 0.20;      // Amplitude relativa da senoide

// Parâmetros usados durante o pré-aquecimento
float dutyPreAquecimento = 0.80;
uint32_t tempoPreAquecimento_ms = 7000;

// Tabelas usadas para armazenar a forma de onda SPWM
float tabelaDuty[MAX_PONTOS_SENO];
bool tabelaSemicicloPositivo[MAX_PONTOS_SENO];

// Controle da posição atual na tabela
volatile uint16_t pontosSeno = 0;
volatile uint16_t indiceSeno = 0;
volatile bool atualizarSPWM = false;

// Timer responsável por marcar quando atualizar o SPWM
hw_timer_t *timer = NULL;

// Estado do pré-aquecimento
bool preAquecendo = true;
uint32_t inicioPreAquecimento = 0;

// Garante que as saídas da ponte H iniciem desligadas
void manterSaidasDesligadas() {
  pinMode(PIN_A, OUTPUT);
  pinMode(PIN_B, OUTPUT);

  digitalWrite(PIN_A, LOW);
  digitalWrite(PIN_B, LOW);
}

// Gera a tabela de duty usada para formar a senoide
void gerarTabelaSPWM(float portadora, float senoide, float m) {
  pontosSeno = (uint16_t)(portadora / senoide); // Pontos por ciclo

  // Limita a quantidade de pontos da tabela
  if (pontosSeno > MAX_PONTOS_SENO) pontosSeno = MAX_PONTOS_SENO;
  if (pontosSeno < 2) pontosSeno = 2;

  for (uint16_t i = 0; i < pontosSeno; i++) {
    float angulo = (2.0 * PI * i) / pontosSeno;
    float seno = sin(angulo);

    // Define se o ponto pertence ao semiciclo positivo ou negativo
    tabelaSemicicloPositivo[i] = seno >= 0;

    // Usa o módulo da senoide para definir o duty
    float valor = fabs(seno) * m;
    if (valor > 1.0) valor = 1.0;

    tabelaDuty[i] = valor * 100.0; // MCPWM usa duty em porcentagem
  }
}

// Configura o periférico MCPWM usado para gerar os sinais PWM
void configurarMCPWM() {
  mcpwm_gpio_init(MCPWM_UNIT_USED, MCPWM0A, PIN_A);
  mcpwm_gpio_init(MCPWM_UNIT_USED, MCPWM0B, PIN_B);

  mcpwm_config_t pwm_config;
  pwm_config.frequency = freqPortadora;
  pwm_config.cmpr_a = 0.0;
  pwm_config.cmpr_b = 0.0;
  pwm_config.counter_mode = MCPWM_UP_COUNTER;
  pwm_config.duty_mode = MCPWM_DUTY_MODE_0;

  mcpwm_init(MCPWM_UNIT_USED, MCPWM_TIMER_USED, &pwm_config);

  // Garante o modo de duty correto nos dois canais
  mcpwm_set_duty_type(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_A, MCPWM_DUTY_MODE_0);
  mcpwm_set_duty_type(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_B, MCPWM_DUTY_MODE_0);

  // Começa com os dois canais desligados
  mcpwm_set_duty(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_A, 0.0);
  mcpwm_set_duty(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_B, 0.0);
}

// Atualiza parâmetros principais e prepara o SPWM para operação
void configurarSPWM(float novaPortadora, float novaSenoide, float novoIndice) {
  freqPortadora = novaPortadora;
  freqSenoide = novaSenoide;
  indiceModulacao = novoIndice;

  gerarTabelaSPWM(freqPortadora, freqSenoide, indiceModulacao);

  indiceSeno = 0; // Reinicia a leitura da tabela

  configurarMCPWM();
}

// Interrupção do timer: apenas sinaliza que o SPWM deve ser atualizado
void IRAM_ATTR onTimer() {
  atualizarSPWM = true;
}

// Aplica o próximo ponto da tabela SPWM nas saídas da ponte H
void aplicarSPWM() {
  float duty;

  // Durante o pré-aquecimento usa duty fixo; depois usa a tabela senoidal
  if (preAquecendo) {
    duty = dutyPreAquecimento * 100.0;
  } else {
    duty = tabelaDuty[indiceSeno];
  }

  // Garante duty dentro dos limites aceitos
  if (duty < 0.0) duty = 0.0;
  if (duty > 100.0) duty = 100.0;

  // Semiciclo positivo aciona A; semiciclo negativo aciona B
  if (tabelaSemicicloPositivo[indiceSeno]) {
    mcpwm_set_duty(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_A, duty);
    mcpwm_set_duty(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_B, 0.0);
  } else {
    mcpwm_set_duty(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_A, 0.0);
    mcpwm_set_duty(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_B, duty);
  }

  // Avança para o próximo ponto da tabela
  indiceSeno++;

  // Ao final do ciclo, volta para o início da senoide
  if (indiceSeno >= pontosSeno) {
    indiceSeno = 0;
  }
}