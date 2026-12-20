"""Inicializa IHM e coleta serial com o botão Play do VS Code."""
from datetime import datetime
import importlib.util
import os
from pathlib import Path
import socket
import subprocess
import sys
import threading
import time
import urllib.request
import webbrowser

PASTA = Path(__file__).resolve().parent
PORTA_WEB = 8501
URL = f"http://127.0.0.1:{PORTA_WEB}"

def verificar_dependencias():
    modulos = ("streamlit", "serial", "pandas", "plotly")
    faltam = [m for m in modulos if importlib.util.find_spec(m) is None]
    if faltam:
        print("Dependências ausentes:", ", ".join(faltam))
        print(f'Instale uma vez: "{sys.executable}" -m pip install -r "{PASTA / "requirements.txt"}"')
        return False
    return True

# Consulta a rota de saúde do Streamlit antes de abrir o navegador.
def aguardar_servidor(processo, limite=40):
    inicio = time.monotonic()
    while time.monotonic()-inicio < limite and processo.poll() is None:
        try:
            with urllib.request.urlopen(URL+"/_stcore/health", timeout=1) as resposta:
                if resposta.status == 200 and resposta.read().strip() == b"ok":
                    return True
        except OSError:
            time.sleep(.25)
    return False

def main():
    if not verificar_dependencias():
        return 1
    # Evita iniciar duas instâncias da interface na mesma porta.
    with socket.socket() as teste:
        try:
            teste.bind(("127.0.0.1", PORTA_WEB))
        except OSError:
            print(f"Porta {PORTA_WEB} ocupada. Encerre a execução anterior e tente novamente.")
            return 1
    os.chdir(PASTA)
    from coletor_serial import acompanhar
    from protocolo import CONEXAO, ESTADO, FILA, salvar
    # Limpa o pedido anterior e sinaliza a inicialização antes de abrir o painel.
    FILA.unlink(missing_ok=True)
    salvar(CONEXAO,conectado=False,detalhe="Iniciando coletor")
    salvar(ESTADO,status="Inicializando")
    # O evento permite solicitar o encerramento do coletor ao fechar o servidor.
    parar=threading.Event()
    coletor=None
    # O horário passado ao servidor delimita o histórico desta execução.
    servidor=subprocess.Popen([
        sys.executable,"-m","streamlit","run",str(PASTA/"app.py"),
        "--server.address=127.0.0.1",f"--server.port={PORTA_WEB}",
        "--server.headless=true","--browser.gatherUsageStats=false"
    ],cwd=PASTA,env={**os.environ,"IHM_INICIO_SESSAO":datetime.now().isoformat(timespec="milliseconds")})
    try:
        if not aguardar_servidor(servidor):
            print("O servidor não respondeu. Consulte as mensagens acima.")
            return 1
        # A leitura serial continua enquanto o navegador atualiza a interface.
        coletor=threading.Thread(target=acompanhar,args=(parar,),name="coletor-serial",daemon=True)
        coletor.start()
        print(f"Dashboard disponível em {URL}. Para encerrar, pressione Ctrl+C.",flush=True)
        if not webbrowser.open(URL):
            print(f"Abra manualmente {URL} no navegador.",flush=True)
        while servidor.poll() is None:
            time.sleep(.2)
        return servidor.returncode
    except KeyboardInterrupt:
        return 0
    finally:
        # Encerra o coletor local. O PWM do dispositivo A permanece sob controle do firmware.
        parar.set()
        if coletor:
            coletor.join(timeout=5)
        if servidor.poll() is None:
            servidor.terminate()
            try:
                servidor.wait(timeout=5)
            except subprocess.TimeoutExpired:
                servidor.kill()
                servidor.wait()
        FILA.unlink(missing_ok=True)
        salvar(CONEXAO,conectado=False,detalhe="Aplicação encerrada")

if __name__ == "__main__":
    raise SystemExit(main())
