#pragma once
#include <Arduino.h>
struct ParRms {
  float autoA=0,fixoA=0;
  // fim em ms desde a partida, j identifica a janela, fs em Hz e gap em µs.
  uint32_t fim=0,j=0,fs=0,gap=0;
  // Número de janelas consecutivas disponíveis para o cálculo dos dois valores RMS.
  unsigned quantidade=0;
  bool valida=false;
};
extern ParRms par;
void limparPar();
void incluirPar(double a2,double f2,unsigned n,uint32_t tempo,uint32_t gap,bool ok);
