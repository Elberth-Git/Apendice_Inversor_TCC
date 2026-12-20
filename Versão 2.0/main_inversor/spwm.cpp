// Atualiza o duty dos canais MCPWM conforme a fase da referência senoidal.
#include "parametros.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "spwm.h"
#include "portadora.h"
#include "fase_spwm.h"
static FaseSPWM referencia;
static float ganho=0;
static bool tabelaInicializada=false;

static SemaphoreHandle_t trava=nullptr;
static TaskHandle_t tarefa=nullptr;
volatile uint32_t ticksPerdidos=0;
volatile bool falhaPWM=false;
static bool pronto=false;
static void falhar(){
  falhaPWM=true;
  mcpwm_set_signal_low(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_A);
  mcpwm_set_signal_low(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_B);
}
// Parâmetros principais do SPWM
float freqPortadora = 1200.0;      // Frequência do PWM
float freqSenoide = 60.0;          // Frequência da senoide desejada
float indiceModulacao = 0.00;      // Amplitude relativa da senoide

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
volatile bool preAquecendo = true;
uint32_t inicioPreAquecimento = 0;

// Garante que as saídas da ponte H iniciem desligadas
void manterSaidasDesligadas() {
  pinMode(PIN_A, OUTPUT);
  pinMode(PIN_B, OUTPUT);

  digitalWrite(PIN_A, LOW);
  digitalWrite(PIN_B, LOW);
}

// Calcular a senoide normalizada apenas na partida, antes de iniciar o timer.
// Durante a operacao, mudar M ou FP nao exige recalcular 512 senos sob a trava.
void gerarTabelaSPWM(float portadora, float senoide, float m) {
  if(!tabelaInicializada){
    pontosSeno=MAX_PONTOS_SENO;
    for(uint16_t i=0;i<pontosSeno/2;++i){
      const float valor=100.0f*sin(2.0*PI*i/pontosSeno);
      // Os dois semiciclos usam a mesma magnitude. O sinal determina o canal ativo.
      tabelaDuty[i]=tabelaDuty[i+pontosSeno/2]=valor;
      tabelaSemicicloPositivo[i]=true;
      tabelaSemicicloPositivo[i+pontosSeno/2]=false;
    }
    tabelaInicializada=true;
  }
  if(trava) xSemaphoreTake(trava,portMAX_DELAY);
  // A trava impede que a tarefa de PWM leia o novo ganho com o passo de fase anterior.
  ganho=m;
  // O avanço de fase usa o período programado, inclusive para FP/60 fracionário.
  referencia.configurar((uint32_t)portadora,(uint32_t)senoide);
  indiceSeno=0;
  if(trava) xSemaphoreGive(trava);
}

// Configura o periférico MCPWM usado para gerar os sinais PWM
void configurarMCPWM() {
  if(mcpwm_gpio_init(MCPWM_UNIT_USED, MCPWM0A, PIN_A) != ESP_OK){falhar();return;}
  if(mcpwm_gpio_init(MCPWM_UNIT_USED, MCPWM0B, PIN_B) != ESP_OK){falhar();return;}

  mcpwm_config_t pwm_config = {};
  pwm_config.frequency = freqPortadora;
  pwm_config.cmpr_a = 0.0;
  pwm_config.cmpr_b = 0.0;
  pwm_config.counter_mode = MCPWM_UP_COUNTER;
  pwm_config.duty_mode = MCPWM_DUTY_MODE_0;

  if(mcpwm_init(MCPWM_UNIT_USED, MCPWM_TIMER_USED, &pwm_config) != ESP_OK){falhar();return;}

  // Garante o modo de duty correto nos dois canais
  if(mcpwm_set_duty_type(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_A, MCPWM_DUTY_MODE_0) != ESP_OK){falhar();return;}
  if(mcpwm_set_duty_type(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_B, MCPWM_DUTY_MODE_0) != ESP_OK){falhar();return;}

  // Começa com os dois canais desligados
  if(mcpwm_set_duty(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_A, 0.0) != ESP_OK){falhar();return;}
  if(mcpwm_set_duty(MCPWM_UNIT_USED, MCPWM_TIMER_USED, MCPWM_OPR_B, 0.0) != ESP_OK){falhar();return;}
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
  BaseType_t despertar=pdFALSE;
  vTaskNotifyGiveFromISR(tarefa,&despertar);
  if(despertar) portYIELD_FROM_ISR();
}

// Aplica o próximo ponto da tabela SPWM nas saídas da ponte H
void aplicarSPWM() {
  float duty;

  // Durante o pré-aquecimento usa duty fixo; depois usa a tabela senoidal
  if (preAquecendo) {
    duty = dutyPreAquecimento * 100.0;
  } else {
    duty = tabelaDuty[indiceSeno]*ganho;
  }

  // Garante duty dentro dos limites aceitos
  if (duty < 0.0) duty = 0.0;
  if (duty > 100.0) duty = 100.0;

  // O semiciclo seleciona a saída ativa. Primeiro zera o duty da outra saída.
  const auto ativo=tabelaSemicicloPositivo[indiceSeno]?MCPWM_OPR_A:MCPWM_OPR_B;
  const auto inativo=ativo==MCPWM_OPR_A?MCPWM_OPR_B:MCPWM_OPR_A;
  if(mcpwm_set_duty(MCPWM_UNIT_USED,MCPWM_TIMER_USED,inativo,0)!=ESP_OK ||
     mcpwm_set_duty(MCPWM_UNIT_USED,MCPWM_TIMER_USED,ativo,duty)!=ESP_OK){
    falhar(); return;
  }
  // A fase escolhe o próximo ponto, que pode não ser o vizinho na tabela.
  indiceSeno=referencia.avancar(pontosSeno);
}
static void rodarPWM(void*){
  for(;;){
    uint32_t n=ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
    xSemaphoreTake(trava,portMAX_DELAY);
    if(pronto && !falhaPWM){
      // Notificações acumuladas indicam perda de atualizações do duty.
      if(n>1){ ticksPerdidos+=n-1; falhar(); }
      else aplicarSPWM();
    }
    xSemaphoreGive(trava);
  }
}
bool iniciarRelogioPWM(){
  if(falhaPWM) return false;
  trava=xSemaphoreCreateMutex();
  if(!trava || xTaskCreate(rodarPWM,"spwm",4096,nullptr,5,&tarefa)!=pdPASS) return false;
  // Com o timer em 1 MHz, cada unidade do alarme corresponde a 1 µs.
  timer=timerBegin(1000000);
  if(!timer) return false;
  timerStop(timer);
  timerAttachInterrupt(timer,&onTimer);
  timerWrite(timer,0);
  timerAlarm(timer,referencia.periodoUs,true,0);
  pronto=true;
  timerStart(timer);
  return true;
}
// Suspende o timer e mantém as saídas baixas durante a troca de frequência.
bool ajustarPortadora(uint32_t hz){
  if(!timer || falhaPWM || !Portadora::valida(hz)) return false;
  if(hz==(uint32_t)freqPortadora) return true;
  timerStop(timer);
  xSemaphoreTake(trava,portMAX_DELAY);
  pronto=false;
  if(mcpwm_set_signal_low(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_A)!=ESP_OK ||
     mcpwm_set_signal_low(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_B)!=ESP_OK ||
     mcpwm_set_frequency(MCPWM_UNIT_USED,MCPWM_TIMER_USED,hz)!=ESP_OK) falhar();
  xSemaphoreGive(trava);
  if(falhaPWM) return false;
  // Recalcula o avanço de fase com a nova portadora e mantém a frequência da senoide.
  gerarTabelaSPWM(hz,freqSenoide,indiceModulacao);
  xSemaphoreTake(trava,portMAX_DELAY);
  if(mcpwm_set_duty(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_A,0)!=ESP_OK ||
     mcpwm_set_duty(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_B,0)!=ESP_OK ||
     mcpwm_set_duty_type(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_A,MCPWM_DUTY_MODE_0)!=ESP_OK ||
     mcpwm_set_duty_type(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_B,MCPWM_DUTY_MODE_0)!=ESP_OK) falhar();
  if(!falhaPWM){
    freqPortadora=hz;
    timerWrite(timer,0);
    timerAlarm(timer,referencia.periodoUs,true,0);
    pronto=true; timerStart(timer);
  }
  xSemaphoreGive(trava);
  return !falhaPWM;
}

bool zeroConfirmado=false, pulsosAtivos=false, paradaSolicitada=false;
void bloquearPWM(){
  if(timer) timerStop(timer);
  if(trava) xSemaphoreTake(trava,portMAX_DELAY);
  // Impede que uma notificação pendente da tarefa volte a atualizar as saídas.
  pronto=false;
  paradaSolicitada=true;
  pulsosAtivos=false;
  preAquecendo=false;
  const auto a=mcpwm_set_signal_low(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_A);
  const auto b=mcpwm_set_signal_low(MCPWM_UNIT_USED,MCPWM_TIMER_USED,MCPWM_OPR_B);
  if(a!=ESP_OK || b!=ESP_OK) falhaPWM=true;
  if(trava) xSemaphoreGive(trava);
}
