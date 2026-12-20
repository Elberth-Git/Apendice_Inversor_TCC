#pragma once
#include <Arduino.h>
void lerSerial();
// Os comandos locais e os recebidos por LoRa passam pelas mesmas verificações.
bool selecionarFrequencia(const String &valor);
bool selecionarNivel(const String &valor);
const char* estadoAtual();
// A parada bloqueia uma nova partida automática até reiniciar o dispositivo.
void encerrar(const char* motivo);
void verificarFalhasPWM();
void verificarPartida();
