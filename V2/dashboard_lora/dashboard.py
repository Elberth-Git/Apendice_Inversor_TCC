# Aplica os estilos da IHM e exibe os controles do inversor.
import streamlit as st
from paginas import telemetria


# O painel aplica o estilo antes de montar o trecho que recebe novas leituras.
def render():
    # Centraliza o estilo dos indicadores, formulários e painéis de diagnóstico.
    st.markdown("""
    <style>
    .stApp {
        background: #f7f9fc;
        color: #0b1620;
    }

    [data-testid="stSidebar"] {
        background: #ffffff;
        border-right: 1px solid #d8e0ea;
        box-shadow: 4px 0 18px rgba(0,0,0,0.08);
    }

    h1, h2, h3, p, label, span {
        color: #0b1620;
    }

    .block-container {
        padding-top: 2rem;
    }

    .status-lora {
        color: white;
        padding: 18px 22px;
        border-radius: 14px;
        font-size: 21px;
        font-weight: 900;
        text-align: center;
        box-shadow: 0 8px 22px rgba(0,0,0,0.20);
        margin-bottom: 22px;
        letter-spacing: 0.3px;
    }

        div[data-testid="stMetric"] {
        background: #ffffff;
        border: 2px solid #d7e6f5;
        border-left: 7px solid #2684ff;
        border-radius: 14px;
        padding: 16px 18px;
        box-shadow: 0 8px 20px rgba(0,0,0,0.12);
        height: auto !important;
        min-height: unset !important;
    }

    div[data-testid="stMetric"] label {
        color: #425466 !important;
        font-weight: 800;
        text-transform: uppercase;
        font-size: 14px;
    }

    div[data-testid="stMetricValue"] {
        color: #2684ff !important;
        font-size: 30px;
        font-weight: 900;
        white-space: normal !important;
        overflow-wrap: break-word !important;
    }

    .stButton > button {
    background: #0866e8 !important;
    color: #ffffff !important;
    border: 1px solid #0866e8 !important;
    border-radius: 8px;
    font-weight: 800 !important;
    font-size: 15px;
    height: 42px;
    width: 100%;
    box-shadow: 0 5px 14px rgba(0,0,0,0.15);
    }

    .stButton > button * {
        color: #ffffff !important;
        font-weight: 800 !important;
    }

    .stButton > button:hover {
        background: #0052bd !important;
        color: #ffffff !important;
    }

    [data-testid="stNumberInput"] input {
        color: #0b1620;
    }

    [data-testid="stVerticalBlock"] {
        gap: 0.75rem;
    }

    .command-title {
        font-size: 24px;
        font-weight: 900;
        color: #0b1620;
        margin-bottom: 8px;
    }

    .command-label {
        font-weight: 800;
        color: #0b1620;
        font-size: 15px;
        margin-bottom: 4px;
    }

    .command-help {
        background: #eef6ff;
        color: #174a7c;
        border: 1px solid #c7ddf5;
        border-radius: 10px;
        padding: 10px 14px;
        font-size: 14px;
        margin-top: 12px;
    }

    div[data-testid="stAlert"] {
        border-radius: 10px;
    }
    [data-testid="stHeader"] {background:transparent;height:0}
    .stMainBlockContainer.block-container {padding:64px 5.5% 40px;max-width:1500px}
    .ihm h1,.ihm h2 {padding:0!important;margin:0;color:#0b1620;letter-spacing:normal}
    .ihm h1 {font-size:31px;line-height:40px;font-weight:700;margin-bottom:10px}
    .ihm h2 {font-size:21px;font-weight:600;line-height:27px;margin:17px 0 9px}
    .ihm h2:last-child {margin-bottom:0}
    .faixa {text-shadow:0 1px 2px #00243b80;font-size:16px;font-weight:800;text-align:center;color:white;line-height:22px;padding:15px 10px;border-radius:11px;box-shadow:0 7px 16px #0003;margin-bottom:20px}
    .grade {display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:10px 12px}
    .cartao {background:white;border:1px solid #d8e2ec;border-left:5px solid #2684ff;border-radius:11px;box-shadow:0 6px 15px #0002;padding:13px 14px;min-height:76px;color:#0b1620}
    .cartao div {text-transform:uppercase;font-size:10px;line-height:18px}
    .cartao strong {font-size:21px;line-height:29px;font-weight:800}
    .stMain:has(.ihm) [data-testid="stHorizontalBlock"] {gap:12px}
    .stMain:has(.ihm) [data-testid="stVerticalBlock"] {gap:9px}
    .ihm h1 {font-size:clamp(23px,2.5vw,33px);line-height:1.22}
    .ihm h2:last-child {margin-bottom:12px}
    .cartao strong {font-size:22px}
    .cartao div {font-size:11px}
    .stMain :is([data-testid="stCaptionContainer"],[data-testid="stAlert"],label) p,
    .stMain [data-testid="stCaptionContainer"],.stMain [data-testid="stExpander"]:not(.st-key-ultimos_dados *) p,
    .stMain [data-testid="stColumn"] p {color:#000!important;font-size:14px;line-height:1.45}
    .stMain [data-testid="stCaptionContainer"] p {font-size:13px}
    .stMain:has(.ihm) [data-testid="stExpander"]:not(.st-key-ultimos_dados *) details {
        border-radius:10px;border:1px solid #c4d6ea;background:#edf5ff;
        box-shadow:0 2px 5px #143a6510}
    .stMain [data-testid="stExpander"]:not(.st-key-ultimos_dados *) summary p {font-weight:600}
    .stMain [data-testid="stColumn"] [data-testid="stForm"],.specs55 {
        background:#fff;border:1px solid #ceddeb;border-top:4px solid #2684ff;
        border-radius:11px;padding:16px 18px;box-shadow:0 4px 12px #15365917;min-height:218px}
    .stMain [data-testid="stColumn"] [data-testid="stForm"] [data-testid="stVerticalBlock"] {gap:12px}
    .stMain [data-testid="stForm"] [data-baseweb="input"] {background:#f5f9ff;border-color:#93add0}
    .stMain [data-testid="stForm"] input {color:black;font-weight:600;font-size:16px}
    .stMain [data-testid="stForm"] [data-testid="InputInstructions"] {display:none}
    .stMain [data-testid="stForm"] button[type="submit"],
    .stMain [data-testid="stFormSubmitButton"] button {
        background:#075bc9!important;border:1px solid #075bc9!important;
        border-radius:8px;min-height:40px;box-shadow:0 2px 5px #0c4d9d25}
    .stMain [data-testid="stFormSubmitButton"] button:hover:enabled {background:#004699!important}
    .stMain [data-testid="stFormSubmitButton"] button:disabled {background:#5d718c!important;border-color:#5d718c!important}
    .stMain [data-testid="stFormSubmitButton"] button p,
    .stMain [data-testid="stFormSubmitButton"] button * {color:white!important;font-weight:700}
    .stMain [data-testid="stColumn"] [data-testid="stForm"] strong,.specs55 b {font-size:17px;color:#000}
    .specs55 {color:black;font-size:13px;display:flex;flex-direction:column;justify-content:space-between;gap:5px}
    .specs55 div {display:flex;justify-content:space-between;gap:8px;border-bottom:1px solid #e5edf6;padding-bottom:5px}
    .specs55 div:last-child {border:0;padding-bottom:0}
    .specs55 span {color:black;text-align:right}
    .stMain [data-testid="stPlotlyChart"] {background:white;border:1px solid #d8e2ec;border-radius:11px;overflow:hidden}
    @media(max-width:700px){.grade{grid-template-columns:1fr}.ihm h1{font-size:23px}}
    .stMain [data-testid="stMarkdownContainer"] p:not(button p),.stMain [data-testid="stMarkdownContainer"] small {color:#000!important;opacity:1} 
    .stMain .stCaption,.stMain .stCaption * {color:#000!important;opacity:1}
    .st-key-painel_serial summary [data-testid="stMarkdownContainer"],
    .st-key-painel_serial summary [data-testid="stMarkdownContainer"]>div {width:100%;min-width:0}
    .st-key-painel_serial summary p {display:flex;align-items:center;flex-wrap:wrap;gap:4px 12px;width:100%}
    .st-key-painel_serial summary strong {margin-left:auto;white-space:nowrap;font-size:13px;font-weight:550;color:#31383d}
    .st-key-serial_b [data-testid="stForm"],.resumo-b>div,.linha-b {
        background:#fff;border:1px solid #dedfe2;border-radius:8px;padding:12px 15px;box-shadow:none;color:#111;min-width:0;overflow-wrap:anywhere}
    .stMain .st-key-painel_serial .st-key-serial_b [data-testid="stFormSubmitButton"] button p {color:#fff!important}
    .st-key-serial_b [data-testid="stForm"] {padding-bottom:28px}
    .st-key-serial_b .linha-b {margin-bottom:15px}
    .st-key-serial_b [data-testid="stSelectbox"] label p {font-weight:600}
    .stMain .st-key-serial_b [data-testid="stFormSubmitButton"] button {
        background:#075bc9!important;border-color:#075bc9!important;border-radius:8px;box-shadow:none}
    .stMain .st-key-serial_b [data-testid="stFormSubmitButton"] button:hover:enabled {background:#004699!important}
    .st-key-serial_b .aviso-b {padding:8px 11px;margin-top:4px;background:#fff8e8;border-radius:5px;font-size:13px;line-height:1.5;color:#664909}
    .resumo-b {display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:10px;margin:3px 0 12px}
    .resumo-b span {display:block;color:#495159;font-size:13px;line-height:20px;margin-bottom:4px}
    .resumo-b b {display:block;color:#000;font-size:20px;line-height:1.3;font-weight:650;font-variant-numeric:tabular-nums}
    .linha-b b {font-size:14px;line-height:22px;font-weight:600}
    .linha-b>div {border-top:1px solid #e6e7e9;margin-top:8px;padding-top:9px;white-space:pre-wrap;overflow-wrap:anywhere;font:13px/1.6 Consolas,monospace;color:#353c41}
    @media(max-width:720px){.resumo-b{grid-template-columns:1fr;gap:8px}}
    </style>
    """, unsafe_allow_html=True)

    # A página de telemetria controla as atualizações periódicas da IHM.
    telemetria.render()
