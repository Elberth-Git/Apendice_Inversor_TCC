# Mantém a interação com o gráfico durante a atualização dos dados.
from pathlib import Path
import streamlit.components.v1 as components
from plotly.offline import get_plotlyjs

PASTA = Path(__file__).resolve().parent / 'componentes' / 'grafico'
# Biblioteca local, da mesma versão do Plotly Python; sem acesso à internet.
js = PASTA / 'plotly.min.js'
# Na primeira execução, cria a cópia do JavaScript que o navegador carrega pelo componente.
if not js.exists():
    js.write_text(get_plotlyjs(), encoding='utf-8')
_componente = components.declare_component('grafico_persistente', path=str(PASTA))

def grafico_interativo(fig, *, key):
    # A chave estável preserva zoom, seleção e visibilidade das curvas entre pacotes.
    fig.update_layout(uirevision=key, selectionrevision=key, legend_uirevision=key)
    _componente(figura=fig.to_json(), altura=int(fig.layout.height or 430), key=key, default=None)
