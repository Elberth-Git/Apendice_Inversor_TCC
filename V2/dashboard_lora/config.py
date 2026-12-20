# Concentra a porta padrão, a taxa serial e os caminhos de registro local.
import os

# Usa a localização do projeto para que o coletor e a interface encontrem os mesmos arquivos.
PASTA_ATUAL = os.path.dirname(os.path.abspath(__file__))
PASTA_DADOS = os.path.join(PASTA_ATUAL, "dados")

# Porta inicial do receptor B. A seleção da IHM pode substituí-la.
PORTA_SERIAL = "COM3"
BAUDRATE = 115200

# O coletor e a IHM compartilham os registros e pedidos na pasta local de dados.
ARQUIVO_CSV = os.path.join(PASTA_DADOS, "dados_lora_v51.csv")
ARQUIVO_COMANDO = os.path.join(PASTA_DADOS, "comando_integrado.json")

