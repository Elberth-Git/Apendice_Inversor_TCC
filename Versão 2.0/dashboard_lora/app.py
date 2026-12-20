# Configura a janela do Streamlit e carrega o painel de telemetria.
import streamlit as st
import dashboard

# O layout amplo reserva espaço para os indicadores e gráficos lado a lado.
st.set_page_config(
    page_title="Dashboard LoRa",
    layout="wide", initial_sidebar_state="collapsed"
)

dashboard.render()

