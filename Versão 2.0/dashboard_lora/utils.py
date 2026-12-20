# Padroniza a leitura dos registros e a apresentação dos gráficos.
from html import escape
import streamlit as st
import pandas as pd


def carregar_csv_seguro(arquivo):
    try:
        # Ignora linhas com excesso de campos durante a leitura do histórico local.
        return pd.read_csv(arquivo, on_bad_lines="skip")
    except Exception as e:
        st.error(f"Erro ao ler CSV: {e}")
        return pd.DataFrame()


def aplicar_layout_plotly(fig):
    fig.update_layout(
        template="plotly_white",
        paper_bgcolor="#ffffff",
        plot_bgcolor="#ffffff",
        font=dict(color="#0b1620"),
        title_font=dict(color="#0b1620", size=20),
        xaxis=dict(gridcolor="#d8e0ea"),
        yaxis=dict(gridcolor="#d8e0ea")
    )
    axis=dict(automargin=True,tickfont=dict(size=13,color="#000"),
              title_font=dict(size=15,color="#000"),title_standoff=14,
              gridcolor="#e0e8f1",zerolinecolor="#acbfd3")
    fig.update_xaxes(**axis)
    fig.update_yaxes(**axis)
    fig.update_layout(legend_font=dict(size=14,color="#000"),font_color="#000")
    # Nos gráficos temporais, reserva espaço para a legenda e para o segundo eixo.
    if fig.layout.xaxis.title.text=="Horário":
        fig.update_xaxes(tickformat="%H:%M:%S",nticks=7,showgrid=False)
        fig.update_layout(margin=dict(l=78,r=75 if hasattr(fig.layout,"yaxis2") else 30,t=94,b=72),
                          title=dict(x=.025,y=.97,xanchor="left",yanchor="top"),
                          legend=dict(orientation="h",x=0,xanchor="left",y=1.02,yanchor="bottom"))
        if hasattr(fig.layout,"yaxis2"):
            fig.update_layout(yaxis2_showgrid=False,yaxis2_tickmode="linear",yaxis2_tick0=0,yaxis2_dtick=20,yaxis2_range=[0,100])
    return fig

def nota(texto):
    # Escapa o texto para exibir mensagens da aplicação sem interpretá-las como HTML.
    st.markdown(f'<div style="color:#000;font-size:14px;line-height:1.45">{escape(texto)}</div>',unsafe_allow_html=True)

