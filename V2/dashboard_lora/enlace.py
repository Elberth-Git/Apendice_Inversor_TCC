"""Estado do enlace recebido pelo coletor da sessão USB atual."""
import time

def situacao(conexao, agora=None):
    # O relógio monotônico mede os atrasos sem depender de ajustes no horário do computador.
    if agora is None:
        agora=time.monotonic()
    if not conexao.get("conectado"):
        return "vermelho","Serial desconectada • aguardando conexão"
    # Verifica a atualização do coletor antes de avaliar o enlace LoRa.
    if not 0 <= agora-conexao.get("pulso",-100) < 5:
        return "vermelho","Coletor sem atualização • verifique a serial de B"
    if conexao.get("problema") and (not conexao.get("tel") or agora-conexao["recebido"]>=6):
        return "vermelho",conexao["problema"]
    # Na primeira conexão, ainda não há horário de recepção para calcular a idade do pacote.
    if not conexao.get("tel"):
        if agora-conexao.get("inicio",agora)>=12:
            return "vermelho","Serial aberta • sem telemetria de A"
        return "amarelo","Serial aberta • aguardando o primeiro pacote de A"
    # Após a primeira recepção, 6 s indicam atraso e 12 s indicam perda do enlace.
    idade=agora-conexao["recebido"]
    if 0 <= idade < 6:
        return "verde",f"Comunicação OK • pacote de A recebido há {idade:.1f} s"
    if 6 <= idade < 12:
        return "amarelo",f"Sinal de A atrasado • {idade:.1f} s sem telemetria"
    return "vermelho",f"Comunicação com A perdida • {idade:.0f} s sem telemetria • Serial aberta"
