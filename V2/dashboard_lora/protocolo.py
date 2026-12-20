"""Protocolo duplo. O ACK confirma o comando, não a forma de onda."""
import json, os, re, time, math, tempfile
from pathlib import Path
from config import PASTA_DADOS, ARQUIVO_COMANDO

FILA = Path(ARQUIVO_COMANDO)
ESTADO = Path(PASTA_DADOS) / "retorno_integrado.json"
CONEXAO = Path(PASTA_DADOS) / "conexao_serial.json"
TEL = "ID M IRMS VEST VCARGA PCARGA FREQ SD COL EST RSSI VALID J AGE FS GAP ZERO DP ZF IFX VFX PFX NJ CAL".split()

def frequencia_valida(texto):
    return bool(re.fullmatch(r"[1-9][0-9]{2,4}", texto)) and 300 <= int(texto) <= 10000

# Converte o comando serial no campo esperado nas mensagens CMD e ACK.
def corpo(cmd):
    if re.fullmatch(r"m(0\.[0-9][0-9]|1\.00)", cmd):
        return "M=" + cmd[1:]
    if cmd.startswith("f") and frequencia_valida(cmd[1:]):
        return "FP=" + cmd[1:]
    raise ValueError("Comando inválido")

# Se VALID for zero, mantém o estado e deixa em branco os campos de medição.
def pacote(linha):
    partes = linha.split(";")
    tipo = partes[0]
    if tipo != "TEL":
        return None
    d = dict(x.split("=",1) for x in partes[1:])
    # Chaves repetidas reduzem o tamanho do dicionário e tornam o pacote ambíguo.
    if len(d)!=len(partes)-1 or d.get("ID")!="A":
        return None
    # Identifica como V1 os pacotes antigos que não informam o modo de calibração.
    d.setdefault("CAL","V1")
    if d["CAL"] not in ("AUTO","FIXO","OFF","V1"): return None
    if not all(k in d for k in TEL) or d["EST"] not in ("RUN","TESTE","PRE","PRONTO","RESIDUAL","DIAG","FALHA","PARADO"):
        return None
    if not all(math.isfinite(float(d[k])) for k in TEL if k not in ("ID","SD","COL","EST","CAL")):
        return None
    # Confere a idade e a quantidade de janelas antes de aceitar os valores elétricos.
    if d["CAL"]=="OFF" or d["VALID"]!="1" or d["NJ"]!="4" or not 0<=float(d["AGE"])<1000 or d["EST"] in ("PRE","RESIDUAL","FALHA","PARADO"):
        d["VALID"]="0"
        for key in ("IRMS","VCARGA","PCARGA","IFX","VFX","PFX"):
            d[key]=""
    return tipo,d

def ler(path):
    try:
        obj=json.loads(path.read_text(encoding="utf8"))
        return obj if isinstance(obj,dict) else {}
    except (OSError,ValueError):
        return {}

# Substitui o arquivo de uma vez para evitar leituras parciais.
def salvar(path, **obj):
    path.parent.mkdir(exist_ok=True,parents=True)
    with tempfile.NamedTemporaryFile(mode="w",dir=path.parent,delete=False,encoding="utf8") as tmp:
        json.dump(dict(obj,ts=time.time()),tmp)
    try:
        for i in range(5):
            try:
                os.replace(tmp.name,path)
                return
            except PermissionError:
                if i==4: raise
                time.sleep(.02)
    finally:
        Path(tmp.name).unlink(missing_ok=True)

# Relaciona o ACK ao comando e ao número de sequência esperado.
def retorno(linha,cmd,seq):
    alvo=corpo(cmd)
    if not seq:
        m=re.fullmatch(r"CMD;ID=B;SEQ=([0-9]{1,5});"+re.escape(alvo),linha)
        if m:
            return m[1],"Aguardando ACK"
    else:
        prefixo=f"ACK;ID=A;SEQ={seq};"
        if linha==prefixo+"OK;"+alvo:
            return seq,"Confirmado por A"
        if linha.startswith(prefixo+"ERRO="):
            return seq,"Recusado: "+linha[len(prefixo)+5:]
        if linha=="TIMEOUT;SEQ="+seq:
            return seq,"Sem ACK • resultado desconhecido"
    return None

# A IHM recebe M em porcentagem e a portadora em hertz inteiros.
def comando_ihm(chave, texto):
    texto = texto.strip()
    if chave == "f":
        if not frequencia_valida(texto):
            raise ValueError("Digite um inteiro de 300 a 10000 Hz, sem pontos ou unidades.")
        return "f" + texto
    if not re.fullmatch(r"[0-9]{1,4}", texto):
        raise ValueError("Digite apenas um número inteiro.")
    valor = int(texto)
    if chave == "m" and 0 <= valor <= 100:
        # Converte o percentual no formato esperado por B. Por exemplo, 50% gera m0.50.
        return f"m{valor // 100}.{valor % 100:02d}"
    raise ValueError("Use 0 a 100%.")

SELECAO = Path(PASTA_DADOS) / "porta_b.json"

# A escolha salva pelo operador tem prioridade sobre a porta padrão.
def porta_escolhida():
    from config import PORTA_SERIAL
    return ler(SELECAO).get("porta") or PORTA_SERIAL

def identificar(linha):
    """Normaliza o enquadramento sem aceitar o eco TX da placa A."""
    if "[LoRa TX]" in linha or "Inversor A..." in linha:
        return None, "A serial parece ser de A. Selecione a porta do receptor B."
    if "TEL;" not in linha:
        return linha, ""
    # Duas ocorrências de TEL indicam que a linha mistura pacotes.
    if linha.count("TEL;")!=1:
        return None, "Dados de dois pacotes na mesma linha"
    corpo_tel="TEL;"+linha.split("TEL;",1)[1].strip().rstrip(";")
    partes=[p.strip() for p in corpo_tel.split(";")]
    if any("=" not in p for p in partes[1:]):
        return None,"Pacote incompleto na serial"
    pares=[tuple(x.strip() for x in p.split("=",1)) for p in partes[1:]]
    campos=dict(pares)
    if len(pares)!=len(campos):
        return None,"Campos repetidos na telemetria"
    if campos.get("ID")!="A":
        return None,"Origem da telemetria diferente de A"
    # O receptor B acrescenta o RSSI ao encaminhar a telemetria de A pela USB.
    if "RSSI" not in campos:
        return None,"Sem RSSI. Confira se a porta é de B."
    faltam=[k for k in TEL if k not in campos and k!="CAL"]
    if faltam:
        return None,"Telemetria incompleta. Faltam "+", ".join(faltam)
    return "TEL;"+";".join(k+"="+v for k,v in pares),""
