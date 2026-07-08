# Apendice_ TCC_Inversor_ Monofásico_SPWM_TCC

# Sistema de Controle e Supervisão Remota para Inversor Monofásico SPWM

Este repositório contém o código-fonte desenvolvido para o Trabalho de Conclusão de Curso (TCC), cujo objetivo é implementar um sistema embarcado para controle, supervisão e monitoramento remoto de um inversor monofásico utilizando modulação SPWM bipolar e comunicação LoRa.

## Objetivo

Desenvolver uma prototipo experimental capaz de:

- Gerar sinais SPWM bipolar para acionamento de uma ponte H;
- Realizar medições de corrente, tensão e potência da carga;
- Registrar dados em cartão SD;
- Permitir supervisão e atuação remota por meio de comunicação LoRa;
- Disponibilizar informações de telemetria para um dispositivo supervisor.

---

## Estrutura do projeto

```
Inversor_monofasico/
│
├── main_inversor/
│   ├── main_inversor.ino
│   ├── spwm.cpp/h
│   ├── medicao.cpp/h
│   ├── sensor_de_corrente.cpp/h
│   ├── lora_comunicacao.cpp/h
│   ├── sd_logger.cpp/h
│   ├── serial_comandos.cpp/h
│   └── alertas.cpp/h
│
└── Heltec_Receptor_B_Dispositivo/
    └── Heltec_Receptor_B_Dispositivo.ino
```

---

## Descrição dos módulos

### SPWM

Responsável pela geração do sinal PWM senoidal bipolar utilizado no acionamento da ponte H.

### Medição

Realiza aquisição das amostras, cálculo dos valores RMS, potência e preparação dos dados de telemetria.

### Sensor de Corrente

Implementa a leitura do sensor ACS712, calibração automática do offset e conversão dos valores medidos.

### Comunicação LoRa

Gerencia o protocolo de comunicação entre o dispositivo do inversor (A) e o dispositivo supervisor (B), incluindo envio de telemetria, recebimento de comandos e confirmação por ACK.

### Registro em Cartão SD

Responsável pelo armazenamento das medições em arquivos CSV.

### Interface Serial

Permite comandos de configuração e depuração durante os ensaios experimentais.

### Alertas

Monitora condições de operação e sinaliza possíveis estados de falha.

---

## Hardware utilizado

- ESP32 Heltec WiFi LoRa V2
- Módulo LoRa SX1276
- Sensor de corrente ACS712
- Ponte H com MOSFETs IRF1404
- Drivers TLP250
- Cartão microSD
- Fonte de alimentação 5 V e 12V
- Carga resistiva

---

## Comunicação

A comunicação entre os dispositivos utiliza protocolo próprio baseado em pacotes de texto contendo:

- TEL (Telemetria)
- CMD (Comandos)
- ACK (Confirmação)

---

## Observações

Este projeto foi desenvolvido exclusivamente para fins acadêmicos como parte do Trabalho de Conclusão de Curso.

Os parâmetros utilizados durante os ensaios experimentais podem ser alterados conforme a configuração do sistema.

---

## Autor

**Seu nome**

Curso de Engenharia De Controle e Automação

Universidade IFMG Campus Ibirité

Ano: 2026
