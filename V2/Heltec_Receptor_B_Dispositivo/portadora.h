#pragma once
#include <stdint.h>
#include <stddef.h>

// Copia local em cada sketch para compilacao independente no Arduino IDE.
namespace Portadora {
inline bool valida(uint32_t hz) { return hz >= 300u && hz <= 10000u; }
// A e B usam o mesmo formato em hertz. O retorno zero indica entrada inválida.
inline uint32_t ler(const char *s, size_t n) {
  // Aceita apenas a representação decimal sem sinal, separadores ou zeros à esquerda.
  if (!s || n < 3 || n > 5 || s[0]=='0') return 0;
  uint32_t hz=0;
  for (size_t i=0; i<n; ++i) {
    if (s[i]<'0' || s[i]>'9') return 0;
    hz=hz*10u+uint32_t(s[i]-'0');
  }
  return valida(hz) ? hz : 0;
}
}
