#pragma once
#include <stdint.h>

// Um ciclo equivale a 1 000 000 unidades. Cada tick avanca FF * periodo_us.
// A referencia acompanha o tempo programado, mesmo quando FP/FF nao e inteiro.
struct FaseSPWM {
  uint32_t fase=0, passo=0, periodoUs=0;
  void configurar(uint32_t hz, uint32_t fundamental) {
    // Arredonda o período para o microssegundo mais próximo.
    periodoUs=(1000000u+hz/2)/hz;
    // O passo representa a fração de um ciclo da senoide percorrida em um intervalo do timer.
    passo=fundamental*periodoUs;
    fase=0;
  }
  uint16_t avancar(uint16_t pontos) {
    // Mantém a fase dentro de um ciclo antes de buscar o ponto mais próximo na tabela.
    fase=(fase+passo)%1000000u;
    // O módulo traz o índice de volta a zero se o arredondamento atingir o fim da tabela.
    return ((fase*pontos+500000u)/1000000u)%pontos;
  }
};
