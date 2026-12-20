# Recebe os pacotes de B e confirma os ajustes pela telemetria de A.
import csv, time, threading
from datetime import datetime
from pathlib import Path
from config import PORTA_SERIAL, BAUDRATE, ARQUIVO_CSV
from protocolo import identificar, porta_escolhida, FILA, ESTADO, CONEXAO, ler, salvar, corpo, retorno, pacote, TEL

MAX_ENVIOS=8

def gravar(d):
    with open(ARQUIVO_CSV,"a",newline="",encoding="utf8") as f:
        w=csv.DictWriter(f,fieldnames=["timestamp"]+TEL,extrasaction="ignore")
        # Escreve o cabeçalho apenas na criação do histórico ou se o arquivo estiver vazio.
        if not f.tell():
            w.writeheader()
        w.writerow(dict(d,timestamp=datetime.now().isoformat(timespec="milliseconds")))

def gravar_zero(d):
    arquivo=Path(ARQUIVO_CSV).with_name("calibracao_v51.csv")
    campos=["timestamp","EST","CAL","ZT","ZERR","ZERO","DP","SD"]
    with arquivo.open("a",newline="",encoding="utf8") as f:
        w=csv.DictWriter(f,fieldnames=campos,extrasaction="ignore")
        if not f.tell():
            w.writeheader()
        w.writerow(dict(d,timestamp=datetime.now().isoformat(timespec="milliseconds")))

def executar(porta, parar=None, nome=None):
    porta_real=nome or PORTA_SERIAL
    # Descarta pedidos de uma conexão anterior ao abrir a porta.
    for arquivo in (FILA,FILA.with_suffix(".m"),FILA.with_suffix(".f")):
        arquivo.unlink(missing_ok=True)
    salvar(ESTADO,status="Coletor iniciado")
    pendentes={}  # um alvo por parâmetro, em ordem de chegada
    falhas={}
    prazos={}
    cmd=seq=""
    online=0
    liberar=0
    janela=False
    def informar(status):
        salvar(ESTADO,cmd=cmd,seq=seq,status=status,falhas=falhas,
               pendentes=[f"{v} (tentativas: {n})" for v,n in pendentes.values()])
        print(f"[IHM] {cmd} {status}",flush=True)
    buffer=bytearray()
    descartando=False
    proximo_status=0
    diag=dict(inicio=time.monotonic())
    erro_csv=""
    while parar is None or not parar.is_set():
        dados=porta.read_until(b"\n",512)
        if descartando:
            descartando=not dados.endswith(b"\n")
            dados=b""
        # Uma leitura pode terminar antes da quebra de linha do pacote.
        buffer.extend(dados)
        linha=""
        if buffer.endswith(b"\n"):
            linha=buffer.decode("ascii",errors="replace").strip()
            buffer.clear()
        elif len(buffer)>512:
            buffer.clear()
            descartando=True
        agora=time.monotonic()
        # O pulso periódico informa que o coletor está ativo mesmo sem pacotes de A.
        if parar is not None and agora>=proximo_status:
            if nome and porta_escolhida()!=nome:
                return
            salvar(CONEXAO, conectado=True, pulso=agora, erro_csv=erro_csv, porta=porta_real, detalhe=f"USB serial {porta_real} aberta",**diag)
            proximo_status=agora+1
        tel=None
        if linha:
            diag.update(linha=linha[:400],linhas=diag.get("linhas",0)+1)
            # Separa as mensagens de diagnóstico da serial dos pacotes que podem alimentar a IHM.
            limpa,problema=identificar(linha)
            if limpa:
                try:
                    tel=pacote(limpa)
                except (ValueError,OverflowError):
                    tel=None
                if limpa.startswith("TEL;") and not tel:
                    problema="Confira EST, CAL e os números do pacote recebido."
            if problema:
                diag.update(problema=problema)
                proximo_status=0
        if linha:
            print(f"[RX SERIAL] {linha}",flush=True)
        if tel:
            _,d=tel
            try:
                gravar(d)
                erro_csv=""
            except OSError as exc:
                erro_csv=f"Falha no registro CSV • {exc}"
                print(erro_csv,flush=True)
            # Registra as tentativas de calibração e a transição para o zero automático.
            if "ZERR" in d or (d["CAL"]=="AUTO" and diag.get("cal")!="AUTO"):
                try:
                    gravar_zero(d)
                except OSError as exc:
                    print(f"Registro de calibração indisponível: {exc}",flush=True)
            diag.update(problema="", aceitos=diag.get("aceitos",0)+1, ultimo_tel=limpa, tel=d, recebido=agora, cal=d["CAL"],motivo=d.get("ZERR","INICIO"),tentativa=d.get("ZT","—"))
            if parar is not None:
                salvar(CONEXAO, conectado=True, pulso=agora, erro_csv=erro_csv,
                       porta=porta_real, detalhe=f"USB serial {porta_real} aberta",**diag)
                proximo_status=agora+1
            ativo=d["EST"] in ("RUN","TESTE") and d["CAL"]!="OFF"
            # Só libera comandos com medição válida e estado operacional.
            janela=ativo and d["VALID"]=="1"
            online=agora+6 if janela else 0
            if not ativo and pendentes:
                for k,(v,_) in pendentes.items():
                    falhas[k]=f"{v} cancelado • A em {d['EST']}"
                pendentes.clear()
                informar("Reenvios cancelados • estado "+d["EST"])
                cmd=seq=""
            elif pendentes and not janela:
                informar("Pausado • aguardando telemetria válida")
            elif janela:
                for chave,(alvo,n) in list(pendentes.items()):
                    campo="M" if chave=="m" else "FREQ"
                    # Confirma o valor na telemetria após o envio, mesmo se o ACK se perder.
                    if n and float(d[campo])==float(alvo[1:]):
                        del pendentes[chave]
                        informar("Confirmado por telemetria • "+alvo)
                        if cmd==alvo:
                            cmd=seq=""
                    elif n>=MAX_ENVIOS and agora>=liberar:
                        del pendentes[chave]
                        falhas[chave]=f"{alvo} sem confirmação após {n} envios. Confira o valor em A."
                        informar(falhas[chave])
                        if cmd==alvo:
                            cmd=seq=""
        # O prazo continua correndo enquanto os reenvios estão suspensos.
        for k,(v,n) in list(pendentes.items()):
            if agora>=prazos[k]:
                del pendentes[k]
                falhas[k]=f"{v} expirou após {n} envios sem confirmação. Confira a comunicação."
                informar(falhas[k])
                if cmd==v:
                    cmd=seq=""
        if cmd and linha:
            r=retorno(linha,cmd,seq)
            if r:
                seq,status=r
                if status.startswith("Recusado"):
                    falhas[cmd[0]]=cmd+" • "+status
                    pendentes.pop(cmd[0],None)
                    informar(status)
                    cmd=seq=""
                # O ACK confirma a resposta de A. A próxima telemetria permite conferir o valor aplicado.
                elif status=="Confirmado por A":
                    informar("ACK recebido • aguardando telemetria")
                elif status.startswith("Sem ACK"):
                    informar("Sem ACK • conferir na próxima telemetria")
                else:
                    informar(status)
        for arquivo in (FILA,FILA.with_suffix(".m"),FILA.with_suffix(".f")):
            if not arquivo.exists(): continue
            pedido=ler(arquivo)
            arquivo.unlink(missing_ok=True)
            novo=pedido.get("cmd")
            # O cancelamento interrompe os reenvios locais e mantém o ajuste já aplicado em A.
            if novo=="cancelar":
                pendentes.clear()
                cmd=seq=""
                for ext in (".m",".f"):
                    FILA.with_suffix(ext).unlink(missing_ok=True)
                informar("Reenvios cancelados pelo operador")
                break
            try:
                corpo(novo)
                # Rejeita pedidos antigos e comandos sem telemetria recente.
                if not 0<=time.time()-pedido["ts"]<2 or agora>=online:
                    raise ValueError
            except (KeyError,TypeError,ValueError):
                falhas["fila"]="Pedido expirado, inválido ou sem enlace. Confira se A está em RUN."
                informar(falhas["fila"])
            else:
                if cmd and cmd[0]==novo[0]:
                    cmd=seq=""
                falhas.pop("fila",None)
                falhas.pop(novo[0],None)
                prazos[novo[0]]=agora+90
                pendentes[novo[0]]=(novo,0)
                informar("Pedido registrado • "+novo)
        # Uma transmissão por TEL válida. Espera o B liberar o rádio.
        if pendentes and janela and agora<online-4.5 and agora>=liberar:
            # Prioriza comandos novos antes de repetir os que aguardam confirmação.
            chave=next((k for k,(_,n) in pendentes.items() if n==0),next(iter(pendentes)))
            cmd,n=pendentes.pop(chave)
            if n>=MAX_ENVIOS:
                pendentes[chave]=(cmd,n)
                continue
            pendentes[chave]=(cmd,n+1)
            seq=""
            janela=False
            porta.write((cmd+"\n").encode("ascii"))
            liberar=time.monotonic()+2.6
            print(f"[TX SERIAL] {cmd}",flush=True)
            informar(f"Tentativa {n+1}/{MAX_ENVIOS} • aguardando resposta de B")

def _acompanhar(parar):
    """Tenta somente a porta configurada; não envia comandos na reconexão."""
    import serial
    Path(ARQUIVO_CSV).parent.mkdir(parents=True,exist_ok=True)
    try:
        while not parar.is_set():
            nome=porta_escolhida()
            FILA.unlink(missing_ok=True)
            salvar(CONEXAO, conectado=False, detalhe=f"Aguardando {nome}")
            salvar(ESTADO,status="Sem conexão serial")
            try:
                with serial.Serial(nome,BAUDRATE,timeout=0.1,write_timeout=1) as porta:
                    print(f"USB serial {nome} conectada.",flush=True)
                    executar(porta,parar,nome)
            except (OSError, serial.SerialException) as exc:
                salvar(CONEXAO,conectado=False,detalhe=f"{nome}: indisponível ou desconectada")
                salvar(ESTADO,status="Sem conexão serial • pedidos anteriores descartados")
                print(f"Aguardando {nome}: {exc}",flush=True)
            finally:
                FILA.unlink(missing_ok=True)
            # Se o operador trocar a porta, tenta a nova conexão sem aguardar o intervalo de reconexão.
            if nome==porta_escolhida(): parar.wait(3)
    finally:
        FILA.unlink(missing_ok=True)
        salvar(CONEXAO,conectado=False,detalhe="Coletor encerrado")
        salvar(ESTADO,status="Coletor encerrado")

def acompanhar(parar):
    # Uma falha transitória de acesso ao CSV ou ao JSON não encerra a thread.
    while not parar.is_set():
        try:
            _acompanhar(parar)
        except OSError as exc:
            print(f"Coletor indisponível: {exc}. Nova tentativa em 3 s.",flush=True)
            parar.wait(3)

if __name__=="__main__":
    parar=threading.Event()
    try:
        acompanhar(parar)
    except KeyboardInterrupt:
        parar.set()
