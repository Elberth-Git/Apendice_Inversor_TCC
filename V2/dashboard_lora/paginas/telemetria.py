# Atualiza medições e gráficos da sessão e encaminha os comandos ao coletor.
from graficos import grafico_interativo
import streamlit as st
import pandas as pd
import os, time
import plotly.express as px
import plotly.graph_objects as go
from plotly.subplots import make_subplots
from config import ARQUIVO_CSV
from utils import aplicar_layout_plotly, carregar_csv_seguro
from protocolo import FILA, ESTADO, CONEXAO, ler, salvar, TEL, comando_ihm
from enlace import situacao
from protocolo import SELECAO, porta_escolhida
from serial.tools.list_ports import comports

def calcular_escala_y(serie):
    if not serie.notna().any():
        return 0,1
    # A margem mínima mantém a curva visível mesmo quando todas as leituras são iguais.
    margem=max(.05,(serie.max()-serie.min())*.15)
    return max(0,serie.min()-margem),serie.max()+margem

from html import escape

from utils import nota

def painel(d, mensagem, cor):
    def valor(k, formato, unidade, fator=1):
        if d is None or pd.isna(d[k]):
            return "—"
        return f"{d[k]*fator:{formato}} {unidade}"
    def bloco(titulo,items):
        cards="".join(f'<div class="cartao"><div>{escape(nome)}</div><strong>{escape(str(v))}</strong></div>' for nome,v in items)
        return f'<h2>{titulo}</h2><div class="grade">{cards}</div>'
    estado=bloco("Estado do sistema",[
        ("Estado",d.EST if d is not None else "—"),("SD",d.SD if d is not None else "—"),("RSSI",valor("RSSI",".0f","dBm"))])
    grandezas=bloco("Grandezas principais",[
        ("Modulação",valor("M",".0f","%",100)),("Frequência portadora",valor("FREQ",".0f","Hz")),
        ("Corrente RMS",valor("IRMS",".3f","A")),("Tensão estimada (VEST)",valor("VEST",".2f","V")),
        ("Tensão da carga (VCARGA)",valor("VCARGA",".2f","V")),("Potência da carga (PCARGA)",valor("PCARGA",".2f","W"))])
    st.markdown(f"""<div class="ihm"><h1>Supervisão em Tempo Real — Inversor SPWM</h1>
<div class="faixa" style="background:{cor};color:{'#382600' if cor=='#FFCA28' else 'white'}">{escape(mensagem)}</div>
{estado}{grandezas}<h2>Controle remoto do inversor</h2></div>""",unsafe_allow_html=True)

# Atualiza a telemetria a cada segundo sem reiniciar o coletor serial.
@st.fragment(run_every=1)
def render():
    # Guarda o início da sessão uma única vez para excluir registros de execuções anteriores.
    if "inicio_sessao_telemetria" not in st.session_state:
        st.session_state.inicio_sessao_telemetria = pd.Timestamp(os.environ.get("IHM_INICIO_SESSAO") or pd.Timestamp.now())
    conexao=ler(CONEXAO)
    nome=porta_escolhida()
    estado,msg=situacao(conexao)
    # Durante a troca de porta, evita associar os dados da conexão anterior à nova seleção.
    if conexao.get("porta",nome)!=nome:
        estado,msg="amarelo","Trocando porta • aguardando nova telemetria"
    msg=f"{nome} • {msg}"
    cor={"verde":"#00C853","amarelo":"#FFCA28","vermelho":"#FF4141"}[estado]
    online=estado=="verde"
    d=None
    if online:
        d=pd.Series(conexao["tel"],dtype=object)
        for k in TEL:
            if k not in ("ID","EST","COL","SD","CAL"):
                d[k]=pd.to_numeric(d[k],errors="coerce")
        msg+=f" • Zero {d.CAL}"
    painel(d,msg,cor)
    agora = time.monotonic()
    porta_ativa = conexao.get("porta")
    # A porta USB pode estar aberta mesmo quando A deixou de transmitir.
    serial_ativa = bool(porta_ativa and conexao.get("conectado") and
                        0 <= agora - conexao.get("pulso", -100) < 5)
    indicador = (f":green[●] {porta_ativa} · Online" if serial_ativa
                 else f":red[●] {nome} · Offline")
    with st.container(key="painel_serial"), st.expander(
        f"Conexão e diagnóstico serial **{indicador}**", expanded=False
    ):
        portas=sorted(set([nome]+[p.device for p in comports()]))
        with st.container(key="serial_b"):
            with st.form("porta_serial",border=False):
                campo,acao=st.columns([3,1],vertical_alignment="bottom")
                with campo:
                    escolha=st.selectbox("Porta USB do dispositivo B",portas,index=portas.index(nome),key="escolher_"+nome)
                with acao:
                    conectar=st.form_submit_button("Alterar porta",use_container_width=True)
                st.markdown("""<style>.ihm-aviso {padding:7px 12px;background:#fff1ce;border:1px solid #ebcf90;border-radius:7px;color:#58401a;font-size:13px;line-height:1.45;overflow-wrap:anywhere}
.ihm-aviso b {color:#674508;font-weight:650}
.ihm-aviso.usb {margin-top:4px}
.ihm-aviso.carga {margin:5px 0 18px;background:#fff;border-color:#c8cdd3;color:#000}
.ihm-aviso.carga b {color:inherit}</style><div class="ihm-aviso usb"><b>Atenção</b> · Selecione apenas a porta de B. Abrir a porta de A pode reiniciar o inversor.</div>""",unsafe_allow_html=True)
                if conectar and escolha!=nome:
                    salvar(SELECAO,porta=escolha)
                    st.rerun()
            recebido = conexao.get("recebido")
            idade = agora - recebido if serial_ativa and recebido is not None else None
            if idade is not None and idade < 0:
                idade = None
            horario = time.strftime("%H:%M:%S", time.localtime(time.time()-idade)) if idade is not None else "—"
            tempo = f"{idade:.1f} s".replace(".", ",") if idade is not None else "—"
            dados_serial = [
                ("Pacotes aceitos", conexao.get("aceitos", 0) if serial_ativa else 0),
                ("Última recepção", horario),
                ("Tempo sem recepção", tempo)]
            resumo = "".join(f"<div><span>{rotulo}</span><b>{escape(str(valor))}</b></div>" for rotulo, valor in dados_serial)
            # Permite quebrar a linha entre campos sem alterar o conteúdo do pacote recebido.
            linha = ";<wbr>".join(escape(campo) for campo in str(conexao.get("ultimo_tel") or "Nenhum pacote aceito nesta conexão.").split(";"))
            st.markdown(f"""<div class="resumo-b">{resumo}</div>
                <div class="linha-b"><b>Último pacote recebido</b><div>{linha}</div></div>""",unsafe_allow_html=True)
        if conexao.get("problema"):
            st.warning(conexao["problema"])
    if not online:
        nota("Envio bloqueado até receber telemetria de A. Confira a porta de B acima.")
    if conexao.get("erro_csv"):
        st.warning(conexao["erro_csv"])
    if d is not None and d.CAL=="FIXO":
        st.warning("Referência fixa de 2,0010 V. Ajuste automático indisponível. Leituras sem correção do zero na partida.")
    elif d is not None and d.CAL=="OFF":
        if d.EST in ("PARADO","FALHA"):
            st.warning("Calibração interrompida. Saídas bloqueadas.")
        elif online:
            motivos={"INICIO":"Estabilizando o sensor","SAT":"ADC saturado","TEMPO":"Falha de amostragem",
                     "TRAVADO":"ADC sem variação","RUIDO":"Ruído elevado","DERIVA":"Zero instável",
                     "FAIXA":"Zero fora de 1,80 a 2,20 V","RMS":"Corrente residual elevada","ADC":"Leitura inválida"}
            erro=conexao.get("motivo","INICIO")
            st.info(f"Calibração automática • tentativa {conexao.get('tentativa','—')} • "
                    f"{motivos.get(erro,erro)} • Manter corrente nula. PWM desligado.")
            if erro not in ("INICIO","TEMPO","SAT","ADC"):
                nota(f"Último candidato {d.ZERO:.5f} V • desvio {d.DP:.5f} V")
    ret=ler(ESTADO)
    status=ret.get("status","Sem retorno do coletor")
    # Exige estado operacional, medição válida e fila disponível antes do envio.
    bloquear=(not online or d is None or d.EST not in ("TESTE","RUN")
              or d.VALID!=1 or FILA.exists())
    for aviso in ret.get("falhas",{}).values():
        st.error(aviso)
    if online and d.EST=="DIAG" and d.CAL=="AUTO":
        st.info("Verificando corrente residual com PWM desligado. Aguarde quatro janelas válidas.")
    if online and d.EST=="PRONTO":
        st.warning("Partida automática em contagem regressiva no OLED de A • 50% e 1200 Hz")
    if online and d.EST=="RESIDUAL":
        st.error("PWM bloqueado • corrente residual acima de 0,100 A. Confira alimentação, GND e sensor sem corrente antes de reiniciar A.")
    if online and d.EST in ("PARADO","FALHA"):
        st.error("PWM desligado. Confira a serial de A e a montagem antes de reiniciar.")
    if online and d.EST=="RUN" and d.VALID!=1:
        st.info("Aguardando medições válidas para liberar os controles.")
    # Inicializa os campos uma única vez para preservar a digitação nas atualizações.
    if online and d.EST=="RUN" and "iniciado" not in st.session_state:
        st.session_state.iniciado=True
        st.session_state.m_cmd=str(round(d.M*100))
        st.session_state.f_cmd=str(int(d.FREQ))
    def controle(coluna,chave,titulo,rotulo,botao):
        with coluna, st.form("form_"+chave,enter_to_submit=True):
            st.markdown("**"+titulo+"**")
            # As frequências dos ensaios são exemplos. A validação aceita toda a faixa configurada.
            ajuda = ("Referências dos ensaios: 1200, 2400 e 3600 Hz. Digite o valor sem separadores. "
                     "A aquisição pode ficar abaixo da meta de 10 amostras por período."
                     if chave=="f" else None)
            entrada=st.text_input(rotulo,key=chave+"_cmd",disabled=bloquear,help=ajuda)
            enviar=st.form_submit_button(botao,use_container_width=True,disabled=bloquear)
            if enviar and not bloquear:
                try:
                    comando=comando_ihm(chave,entrada)
                    # Usa arquivos separados para que um ajuste de M não substitua um de frequência.
                    arquivo=FILA.with_suffix("."+chave)
                    if arquivo.exists():
                        st.warning("O coletor ainda está lendo o pedido anterior. Repita o envio.")
                    else:
                        # A gravação coloca o pedido na fila. O coletor acompanha o envio e a confirmação.
                        salvar(arquivo,cmd=comando)
                        st.info(f"Na fila • {comando}")
                except (OSError,ValueError) as exc:
                    st.error(str(exc))
    a,b,c=st.columns(3)
    controle(a,"m","Modulação","Valor inteiro de 0 a 100 (%)","Enviar modulação")
    controle(b,"f","Frequência portadora","Valor inteiro de 300 a 10000 Hz","Enviar frequência")
    with c:
        st.markdown("""<div class="specs55"><b>Especificações do sistema</b>
        <div><strong>Placa</strong><span>Heltec WiFi LoRa 32 V2</span></div>
        <div><strong>Microcontrolador</strong><span>ESP32</span></div>
        <div><strong>Comunicação</strong><span>LoRa · 915 MHz</span></div>
        <div><strong>Enlace</strong><span>Ponto a ponto</span></div>
        <div><strong>Função</strong><span>Supervisão e atuação remota</span></div>
        </div>""", unsafe_allow_html=True)
    detalhe_serial = " • ".join(filter(None,[conexao.get("detalhe","Aguardando o coletor"),ret.get("cmd"),
                               f"SEQ {ret['seq']}" if ret.get("seq") else "",status]))
    st.markdown(f"""<div style="display:flex;flex-direction:column;gap:8px;padding:12px 14px;margin:10px 0 18px;background:#fff;border:1px solid #d8e2ec;border-radius:9px;color:#0b1620;font-size:13px;line-height:1.55;overflow-wrap:anywhere;">
    <div>VCARGA e PCARGA são valores calculados considerando R = 6,86 Ω (lâmpada 12 V / 21 W).</div>
    <div style="border-top:1px solid #e5edf6;padding-top:8px;"><strong>Conexão:</strong> {escape(detalhe_serial)}</div>
    </div>""", unsafe_allow_html=True)
    if ret.get("pendentes"):
        st.info("Aguardando confirmação por telemetria • "+", ".join(ret["pendentes"])+
                ("" if online else " • Reenvio pausado até voltar o sinal"))
        if st.button("Cancelar reenvios", disabled=FILA.exists()):
            salvar(FILA,cmd="cancelar")
            nota("O cancelamento não desfaz comandos já transmitidos.")
    with st.expander("Comparação dos offsets e diagnóstico da aquisição"):
        def numero(v, casas=4, fator=1):
            return "—" if pd.isna(v) else f"{v*fator:.{casas}f}".replace(".", ",")
        st.markdown("""<style>
        .aq-table-wrap {overflow-x:auto;background:white;border:1px solid #d8e2ec;border-radius:10px;margin:4px 0 14px;}
        .aq-table {width:100%;border-collapse:collapse;font-size:13px;white-space:nowrap;}
        .aq-table th,.aq-table td {padding:13px 14px;text-align:right;border-bottom:1px solid #e0e8f1;}
        .aq-table th {background:#f5f8fc;font-weight:750;}
        .aq-table th:first-child,.aq-table td:first-child {text-align:left;}
        .aq-table tr:last-child td {border-bottom:0;}
        .aq-dot {display:inline-block;width:10px;height:10px;border-radius:50%;margin-right:8px;}
        .aq-grid {display:grid;grid-template-columns:repeat(auto-fit,minmax(160px,1fr));gap:10px;margin:4px 0 12px;}
        .aq-item {background:#fff;border:1px solid #d8e2ec;border-radius:9px;padding:10px 12px;min-width:0;}
        .aq-label {font-size:13px;margin-bottom:5px;}
        .aq-value {font-size:15px;font-weight:700;font-variant-numeric:tabular-nums;}
        </style>""", unsafe_allow_html=True)
        if d is not None and d.VALID==1 and d.CAL in ("AUTO","V1"):
            linhas = ""
            for nome, cor, campos in [("Fixo","#DC2626",["ZF","IFX","VFX","PFX"]),("Automático","#075bc9",["ZERO","IRMS","VCARGA","PCARGA"])]:
                celulas = "".join(f"<td>{numero(d.get(c))}</td>" for c in campos)
                linhas += f'<tr><td><span class="aq-dot" style="background:{cor}"></span><b>{nome}</b></td>{celulas}</tr>'
            st.markdown('<div class="aq-table-wrap"><table class="aq-table"><thead><tr><th>Estratégia</th><th>Offset (V)</th><th>Corrente RMS (A)</th><th>Tensão estimada (V)</th><th>Potência estimada (W)</th></tr></thead><tbody>'+linhas+'</tbody></table></div>',unsafe_allow_html=True)
        else:
            st.caption("Comparação disponível quando a calibração automática estiver válida.")
        def indicador(nome, valor):
            return f'<div class="aq-item"><div class="aq-label">{nome}</div><div class="aq-value">{valor}</div></div>'
        st.markdown("**Diagnóstico da aquisição**")
        nj = numero(d.get("NJ"),0) + " / 4" if d is not None else "—"
        # FS/FREQ estima as amostras por período da portadora na janela recente.
        razao = d.FS/d.FREQ if d is not None and d.FREQ>0 and d.FS>0 and 0<=d.AGE<1000 else None
        por_periodo = numero(razao,2) if razao is not None else "—"
        fs = numero(d.get("FS"),2,.001) + " kHz" if d is not None and pd.notna(d.get("FS")) else "—"
        dp = numero(d.get("DP"),2,1000) + " mV" if d is not None and d.CAL in ("AUTO","V1") and pd.notna(d.get("DP")) else "—"
        st.markdown('<div class="aq-grid">'+indicador("Janelas válidas",nj)+indicador("Amostragem efetiva",fs)+indicador("Amostras por período",por_periodo)+indicador("Desvio padrão do zero",dp)+'</div>',unsafe_allow_html=True)
        if razao is not None and razao < 10:
            st.caption("Amostragem abaixo da meta de 10 amostras por período da portadora. "
                       "A validade da janela também depende dos demais critérios de aquisição.")
        st.markdown('<div class="ihm-aviso carga"><b>Comparação sob carga</b> · Uma corrente RMS menor não indica maior exatidão. Compare as duas leituras com uma medição de referência.</div>',unsafe_allow_html=True)
    df=pd.DataFrame()
    if os.path.exists(ARQUIVO_CSV):
        df=carregar_csv_seguro(ARQUIVO_CSV)
        # Ignora históricos com colunas incompatíveis com o formato atual de telemetria.
        if not set(TEL+["timestamp"]).issubset(df.columns):
            df=pd.DataFrame()
        else:
            df=df.dropna(subset=["timestamp","EST","VALID","RSSI"]).copy()
            df["timestamp"]=pd.to_datetime(df["timestamp"],errors="coerce")
            df=df.dropna(subset=["timestamp"])
            # Filtra a sessão antes de selecionar os últimos 120 registros.
            df=df.loc[df["timestamp"] >= st.session_state.inicio_sessao_telemetria].tail(120).copy()
            for k in TEL:
                if k not in ("ID","EST","COL","SD","CAL"):
                    df[k]=pd.to_numeric(df[k],errors="coerce")
            # Interrompe as curvas de medição quando a aquisição é inválida.
            df.loc[df.VALID!=1,["IRMS","VCARGA","PCARGA","IFX","VFX","PFX"]]=float("nan")
            df["janela"]=df["timestamp"]
    if df.empty:
        nota("Aguardando dados de telemetria da sessão atual.")
        return
    df_plot = df.tail(120).copy()
    df_plot["M_percentual"] = df_plot["M"] * 100

    st.subheader("Tendência recente")

    # GRÁFICO 1 — CORRENTE RMS

    y_min_i, y_max_i = calcular_escala_y(df_plot["IRMS"])

    fig_i = go.Figure()

    fig_i.add_trace(go.Scatter(
        x=df_plot["janela"],
        y=df_plot["IRMS"],
        mode="lines+markers",
        name="Offset em uso",
        line=dict(width=2.5,color="#075bc9"),
        marker=dict(size=5)
    ))

    fig_i.add_trace(go.Scatter(x=df_plot["janela"],y=df_plot["IFX"].where(df_plot.CAL!="FIXO"),mode="lines+markers",name="Offset fixo (2,001 V)",line=dict(width=2.5,color="#DC2626"),marker=dict(size=5)))
    y_min_i,y_max_i=calcular_escala_y(pd.concat([df_plot.IRMS,df_plot.IFX]))
    fig_i.update_layout(
        title="Histórico de corrente RMS",
        xaxis_title="Horário",
        yaxis_title="Corrente RMS (A)",
        yaxis=dict(autorange=True),
        height=430,
        showlegend=True
    )

    grafico_interativo(aplicar_layout_plotly(fig_i), key="telemetria_fig_i")

    # GRÁFICO 2 — RESPOSTA À MODULAÇÃO

    # Usa escalas independentes para corrente em ampères e modulação em porcentagem.
    fig_m = make_subplots(specs=[[{"secondary_y": True}]])

    fig_m.add_trace(
        go.Scatter(
            x=df_plot["janela"],
            y=df_plot["IRMS"],
            mode="lines",
            name="Corrente RMS (A)",
            line=dict(width=2.5,color="#075bc9")
        ),
        secondary_y=False
    )

    fig_m.add_trace(
        go.Scatter(
            x=df_plot["janela"],
            y=df_plot["M_percentual"],
            mode="lines",
            name="Índice de modulação (%)",
            line=dict(width=2.5, color="#DC2626",dash="dash")
        ),
        secondary_y=True
    )

    fig_m.update_layout(
        title="Resposta da corrente à variação da modulação",
        xaxis_title="Horário",
        height=430,
        legend=dict(
            orientation="h",
            yanchor="bottom",
            y=1.02,
            xanchor="right",
            x=1
        )
    )

    fig_m.update_yaxes(
        title_text="Corrente RMS (A)",
        secondary_y=False
    )

    fig_m.update_yaxes(
        title_text="Índice de modulação (%)",
        range=[0, 100],
        secondary_y=True
    )

    grafico_interativo(aplicar_layout_plotly(fig_m), key="telemetria_fig_m")

    # GRÁFICO 3 — RSSI LORA

    fig_rssi = px.line(
        df_plot,
        x="janela",
        y="RSSI",
        markers=True,
        title="Intensidade do sinal LoRa",labels={"janela":"Horário","RSSI":"RSSI (dBm)"}
    )

    fig_rssi.update_traces(line_color="#075bc9",marker_size=5)
    fig_rssi.update_layout(
        xaxis_title="Horário",
        yaxis_title="Potência recebida · RSSI (dBm)",
        height=360
    )

    grafico_interativo(aplicar_layout_plotly(fig_rssi), key="telemetria_fig_rssi")

    with st.container(key="ultimos_dados"), st.expander("Ver últimos dados recebidos"):
        st.dataframe(df.tail(10), use_container_width=True)