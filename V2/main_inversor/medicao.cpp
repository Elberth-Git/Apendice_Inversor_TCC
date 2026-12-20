// Amostra a corrente e calcula os valores eficazes em janelas nominais de 250 ms.
#include "serial_comandos.h"
#include "par_rms.h"
#include "comparar_zero.h"
#include "medicao.h"

#include "spwm.h"
#include "sensor_de_corrente.h"
#include "sd_logger.h"

// CONTROLE DO ENSAIO OFICIAL DE MODULAÇÃO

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

// CONTROLE DO TESTE AUTOMÁTICO DE DUTY

bool modoTesteDuty = false;

float listaDutyTeste[] = {0.10, 0.20, 0.30, 0.50, 0.80, 1.00};

const uint8_t qtdDutyTeste =
  sizeof(listaDutyTeste) / sizeof(listaDutyTeste[0]);

uint8_t indiceDutyTeste = 0;

const uint16_t janelasPorDuty = 8;
uint16_t janelaAtualDuty = 0;

// CONSTANTES ELÉTRICAS DO ENSAIO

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

// Estima a tensão RMS pela corrente medida e pela resistência nominal da lâmpada.
float calcularTensaoCalculadaCarga(float correnteRms) {
  // A estimativa usa resistência constante e não acompanha a variação térmica da lâmpada.
  return correnteRms * RESISTENCIA_NOMINAL_CARGA_OHM;
}

// Potência estimada pelo controle
float calcularPotenciaEstimadaControle(float tensaoEstimadaControle, float correnteRms) {
  return tensaoEstimadaControle * correnteRms;
}

// Potência estimada com resistência nominal constante (I²R).
float calcularPotenciaCalculadaCarga(float correnteRms) {
  return correnteRms * correnteRms * RESISTENCIA_NOMINAL_CARGA_OHM;
}

// CONFIGURAÇÃO DINÂMICA DA AMOSTRAGEM DO ACS712

const uint8_t FATOR_AMOSTRAGEM_PORTADORA = 10;
const uint16_t tempoJanelaRms_ms = 250;

uint32_t intervaloAmostra_us = 100;
uint16_t amostrasPorJanela = 2500;

// 1 s de estabilização antes de salvar janelas após cada troca
const uint16_t tempoEstabilizacaoNivel_ms = 1000;
bool aguardandoEstabilizacao = false;
uint32_t inicioEstabilizacao_ms = 0;

void atualizarParametrosAmostragem() {
  // O intervalo define a taxa nominal. A taxa efetiva usa o tempo medido na janela.
  float taxaAmostragem = freqPortadora * FATOR_AMOSTRAGEM_PORTADORA;

  intervaloAmostra_us =
    (uint32_t)(1000000.0f / taxaAmostragem);

  if (intervaloAmostra_us < 1) {
    intervaloAmostra_us = 1;
  }

  // Este valor é nominal. A janela real fecha pelo tempo transcorrido desde a primeira amostra.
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

// VARIÁVEIS DA COLETA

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

// FUNÇÕES AUXILIARES

static double somaFixa2=0,somaAuto2=0;
static uint32_t inicioUs=0,lacuna=0;
static bool semSaturacao=true;
void limparAcumuladoresColeta() {
  somaFixa2=somaAuto2=0; lacuna=0; semSaturacao=true;
  sumI = 0.0f;
  sumI2 = 0.0f;
  contadorAmostras = 0;
}

// Descarta as amostras do ajuste anterior antes de estabilizar o novo ponto.
void iniciarEstabilizacaoNivel() {
  // Descarta as amostras do ajuste anterior para não combinar dois níveis no mesmo RMS.
  limparPar();
  aguardandoEstabilizacao = true;
  inicioEstabilizacao_ms = millis();
  ultimaAmostra_us = micros();
  limparAcumuladoresColeta();

  Serial.println();
  Serial.print("Estabilizando nivel por ");
  Serial.print(tempoEstabilizacaoNivel_ms);
  Serial.println(" ms...");
}

// TESTE AUTOMÁTICO DE DUTY

void iniciarModoTesteDuty() {
  if (!sdOk) {
    Serial.println("Nao foi possivel iniciar teste: SD indisponivel.");
    return;
  }

  atualizarParametrosAmostragem();

  modoTesteDuty = true;
  modoEnsaioModulacao = false;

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

// ENSAIO OFICIAL DE MODULAÇÃO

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

// FECHA JANELA RMS E SALVA CSV

void salvarJanelaCSV() {
  if (contadorAmostras == 0) return;

  // O CSV registra a janela individual. A telemetria agrega até quatro janelas.
  float rmsFixo=sqrt(somaFixa2/contadorAmostras);
  incluirPar(somaAuto2,somaFixa2,contadorAmostras,ultimaAmostra_us-inicioUs,lacuna,semSaturacao);
  // Três janelas inválidas consecutivas com pulsos ativos interrompem o PWM.
  static unsigned ruins=0;
  if(!pulsosAtivos || par.valida) ruins=0;
  else if(++ruins>=3){falhaPWM=true;encerrar("Tres janelas invalidas.");return;}
  float currentMean = sumI / contadorAmostras;
  float currentRms = sqrt(somaAuto2 / contadorAmostras);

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

  else if (coletaAtiva) {
    if (sdOk) {
      File file = SD.open(filename, FILE_APPEND);

      if (file) {
        // Grava os resultados dos dois offsets junto com a taxa efetiva, a maior lacuna e a validade.
        size_t gravados=file.printf("%lu,%lu,%s,%.3f,%.0f,%.4f,%.5f,%.5f,%.5f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%u,%lu,%lu,%d,%s\n",
          (unsigned long)millis(),(unsigned long)par.j,estadoAtual(),
          indiceModulacao,freqPortadora,tensaoEstimadaControle,ZERO_FIXO_V,acsOffset,dpZero,
          rmsFixo,calcularTensaoCalculadaCarga(rmsFixo),calcularPotenciaCalculadaCarga(rmsFixo),
          currentRms,tensaoCalculadaCarga,potenciaCalculadaCarga,(unsigned)contadorAmostras,
          (unsigned long)par.fs,(unsigned long)par.gap,(int)par.valida,modoZero());
        if(!gravados||file.getWriteError()) sdOk=false;
        file.close();
      } else {
        sdOk=false;
      }
      if (!sdOk) Serial.println("Falha no CSV. Aquisicao RMS continua.");
    }
  }

  if(!par.valida) Serial.println("Janela descartada da telemetria.");

  limparAcumuladoresColeta();
}

// COLETA CONTÍNUA

void atualizarColeta() {


  // A aquisição usa o ACS712. O canal de tensão direta está inativo.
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
    Serial.println("Fim do registro normal. Aquisicao RMS continua.");
  }

  // Esperar o inicio original. Apos o encerramento do registro (normal ou
  // ensaio), seguir calculando janelas completas sem anexar linhas ao CSV.
  if ((!coletaAtiva && !coletaFinalizada) || preAquecendo) return;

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
    // A maior lacuna revela atrasos pontuais que a taxa média pode ocultar.
    if(!contadorAmostras) inicioUs=agora_us;
    else if(agora_us-ultimaAmostra_us>lacuna) lacuna=agora_us-ultimaAmostra_us;
    ultimaAmostra_us=agora_us;
    int adc=analogRead(currentPin);
    if(adc<=0 || adc>=4095) semSaturacao=false;
    float v=adcToVoltage(adc)/acsDividerFactor;
    // Usa a mesma leitura do ADC para comparar o zero automático e o fixo.
    float ia=(acsOffset-v)/acsSensitivity, iF=(ZERO_FIXO_V-v)/acsSensitivity;
    // Mesmo limiar do original para as duas estrategias.
    if(fabs(ia)<0.05f) ia=0;
    if(fabs(iF)<0.05f) iF=0;
    somaAuto2+=ia*ia; somaFixa2+=iF*iF;
    sumI+=ia; sumI2+=ia*ia;
    ++contadorAmostras;
    if(agora_us-inicioUs>=250000UL) salvarJanelaCSV();
  }
}
