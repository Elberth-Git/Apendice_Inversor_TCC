// Compara os dois offsets usando as mesmas amostras em até quatro janelas válidas.
#include "spwm.h"
#include "par_rms.h"
#include <math.h>
ParRms par;
static double auto2[4],fixo2[4];
static unsigned ns[4],pos;
void limparPar(){
  pos=0;
  par.quantidade=0;
  par.autoA=par.fixoA=0;
}
void incluirPar(double a2,double f2,unsigned n,uint32_t tempo,uint32_t gap,bool ok){
  ++par.j;
  par.fim=millis();
  par.gap=gap;
  // Entre a primeira e a última amostra existem n − 1 intervalos.
  par.fs=tempo && n>1?(n-1)*1000000ULL/tempo:0;
  // A taxa mínima exigida acompanha a portadora. O limite de lacuna é de 2 ms.
  par.valida=ok && n>=100 && tempo>=250000 && tempo<=260000 &&
             gap<=2000 && par.fs>=2*freqPortadora && isfinite(a2) && isfinite(f2);
  // Uma janela inválida interrompe a sequência exigida pela telemetria.
  if(!par.valida){limparPar();return;}
  // Ao completar quatro posições, a próxima janela substitui a mais antiga.
  auto2[pos]=a2;fixo2[pos]=f2;ns[pos]=n;
  pos=(pos+1)%4;
  if(par.quantidade<4)++par.quantidade;
  // Soma os quadrados e pondera pelo total de amostras das janelas disponíveis.
  double sa=0,sf=0; uint32_t total=0;
  for(unsigned i=0;i<par.quantidade;i++){sa+=auto2[i];sf+=fixo2[i];total+=ns[i];}
  par.autoA=sqrt(sa/total);
  par.fixoA=sqrt(sf/total);
}
