<div align="center">

# 📡 Comunicação sem fio com nRF24L01 + ESP32

### Grupo 2 · Comunicação de Dados · UTFPR Apucarana

![ESP32](https://img.shields.io/badge/ESP32-DevKit-E7352C?logo=espressif&logoColor=white)
![nRF24L01](https://img.shields.io/badge/R%C3%A1dio-nRF24L01-1f6feb)
![Arduino](https://img.shields.io/badge/Arduino-C%2B%2B-00979D?logo=arduino&logoColor=white)
![Canal](https://img.shields.io/badge/Canal-30%20(2,430%20GHz)-8957e5)
![Web Serial](https://img.shields.io/badge/Interface-Web%20Serial-1f9d55)

Dois ESP32 conversam por rádio **nRF24L01** usando um **protocolo próprio com CRC-8**,
controle de sequência, detecção de timeout e reconexão automática.
Um monitor web em tempo real mostra tudo e permite medir o desempenho por distância.

</div>

## 🎯 Visão geral

A comunicação é **bidirecional** entre dois nós:

| Nó | Entrada | Saída | Envia para o outro |
|:--:|---------|-------|--------------------|
| **ESP32 A** | Potenciômetro (ADC, 0–4095) | LED liga/desliga | Valor do potenciômetro |
| **ESP32 B** | Botão (com `INPUT_PULLUP`) | LED com brilho PWM | Estado do botão |

- 🎚️ Girar o **potenciômetro do A** muda o **brilho do LED do B**.
- 🔘 Apertar o **botão do B** acende o **LED do A**.

Além da aplicação, o projeto foca em **medir a qualidade do enlace**: taxa de entrega, latência,
pacotes perdidos, duplicados, erros de CRC, timeouts e reconexões.

## ⚙️ Como funciona

````mermaid
flowchart LR
    subgraph A["ESP32 A"]
        POT["Potenciômetro<br/>GPIO 34"] --> LA["Lógica A"]
        LA --> LEDA["LED<br/>GPIO 26"]
    end
    subgraph B["ESP32 B"]
        BTN["Botão<br/>GPIO 27"] --> LB["Lógica B"]
        LB --> LEDB["LED PWM<br/>GPIO 26"]
    end
    LA -- "TIPO_POT (0–4095)" --> LB
    LB -- "TIPO_BOTAO (0/1)" --> LA
    LA <-. "nRF24L01 · canal 30" .-> LB
    LA -- USB / Serial --> PC["💻 Monitor web"]
    LB -- USB / Serial --> PC
````

**Fluxo de cada nó (loop principal):**

1. Lê comandos da serial.
2. Recebe pacotes do rádio e valida o **CRC-8**.
3. Confere se os campos do pacote são válidos e classifica a sequência: descarta duplicados e atrasados, conta os perdidos e ressincroniza se o outro nó reiniciar.
4. Envia seu dado periodicamente (o **B** também envia imediatamente quando o botão muda, com *debounce* de 30 ms).
5. Verifica a conexão: timeout, desconexão e tentativa de reconexão.
6. Imprime estatísticas.

## 📦 Protocolo de comunicação

Cada pacote tem **7 bytes** (`__attribute__((packed))`):

| Campo | Tamanho | Descrição |
|-------|:------:|-----------|
| `origem` | 1 byte | `'A'` ou `'B'` |
| `tipo` | 1 byte | `1` = potenciômetro · `2` = botão |
| `seq` | 2 bytes | Número de sequência (detecta perda e duplicação) |
| `dado` | 2 bytes | Valor do potenciômetro (0–4095) ou do botão (0/1) |
| `crc` | 1 byte | **CRC-8** (polinômio `0x07`) sobre os 6 primeiros bytes |

### Configuração do rádio

| Parâmetro | Valor |
|-----------|-------|
| Canal | **30** |
| Taxa | 1 Mbps |
| CRC do hardware | 16 bits |
| Auto-ACK | Ativado |
| Retransmissões | 5 × 15 (delay `5`, tentativas `15`) |
| Payload | 7 bytes (tamanho fixo) |
| Endereços | `GRP2A` (A) e `GRP2B` (B) |
| Potência padrão | LOW (ajustável de MIN a MAX) |

### Camadas de proteção

O projeto usa **três verificações de integridade** em níveis diferentes:

1. **CRC-16 do nRF24L01** (hardware): o rádio descarta quadros corrompidos no ar.
2. **CRC-8 próprio** (software): valida o conteúdo do pacote já na aplicação. É o que a interface demonstra ao **injetar um erro de CRC** de propósito.
3. **Validação dos campos** (software): mesmo com o CRC correto, o pacote só é aceito se a origem for o outro nó, o tipo existir e o valor estiver na faixa esperada (potenciômetro de 0 a 4095, botão 0 ou 1). Os recusados são contados como *fora do protocolo*.

### Controle de conexão

| Situação | Regra |
|----------|-------|
| **Timeout** | Nada recebido do outro nó por mais de **1 s** |
| **Desconectado** | **10 falhas seguidas** de envio **ou** mais de **3 s** sem receber |
| **Reconexão** | A cada **2 s** o rádio é reconfigurado até voltar a comunicar |
| **Sequência** | Janela das últimas 32 sequências: detecta duplicados mesmo fora de ordem, aguenta a virada de 65535 para 0 e ressincroniza se o outro nó reiniciar |
| **Ao desconectar** | O LED controlado remotamente é apagado (fail-safe) |

> **Mapeamento do brilho:** o B converte `dado / 16` (0–4095 → 0–255) e aplica com `analogWrite`.

## 🔌 Hardware e ligações

### Materiais

- 2 × ESP32 (DevKit)
- 2 × módulo nRF24L01
- 1 × potenciômetro (no A)
- 1 × botão (no B)
- 2 × LED + resistor
- Jumpers e protoboard

### Pinagem

**Rádio nRF24L01 (igual nos dois ESP32)**

| nRF24L01 | ESP32 |
|:--------:|:-----:|
| VCC | 3V3 |
| GND | GND |
| CE | GPIO 4 |
| CSN | GPIO 5 |
| SCK | GPIO 18 |
| MISO | GPIO 19 |
| MOSI | GPIO 23 |

**Periféricos**

| Nó | Componente | GPIO | Observação |
|:--:|-----------|:----:|-----------|
| A | Potenciômetro | 34 | Entrada analógica (média de 4 leituras) |
| A | LED | 26 | Liga/desliga |
| B | Botão | 27 | `INPUT_PULLUP`: apertado = `LOW` |
| B | LED | 26 | Brilho por PWM |

> ⚠️ **Alimente o nRF24L01 com 3,3 V.** Um capacitor de 10 µF entre VCC e GND, próximo ao módulo, ajuda muito a estabilizar o rádio.

## 🗂️ Estrutura do repositório

````text
.
├── projeto_A.ino            # Firmware do ESP32 A (potenciômetro → B, LED ← botão do B)
├── projeto_B.ino            # Firmware do ESP32 B (botão → A, LED PWM ← potenciômetro do A)
├── interface_grupo2.html    # Monitor web (Web Serial) para os dois ESP32
├── diag_radio.ino           # Diagnóstico de ligação do rádio via SPI
├── teste_conjunto_A.ino     # Teste de bancada A (validação de montagem)
├── teste_conjunto_B.ino     # Teste de bancada B (validação de montagem)
└── README.md
````

## 🚀 Como usar

### 1. Pré-requisitos

- [Arduino IDE](https://www.arduino.cc/en/software) com o **suporte a placas ESP32** instalado
- Biblioteca **RF24** (by TMRh20), instalável pelo Gerenciador de Bibliotecas
- **Google Chrome** ou **Microsoft Edge** (a interface usa a *Web Serial API*)

### 2. Verifique a montagem (recomendado)

1. Grave o `diag_radio.ino` em cada ESP32.
2. Abra o Monitor Serial a **115200 baud**.
3. Procure por `[OK] o radio responde certinho no SPI!`. Se aparecer outra mensagem, ela indica qual fio conferir.
4. Em seguida, grave `teste_conjunto_A.ino` e `teste_conjunto_B.ino` para validar o par de rádios.

### 3. Grave o firmware final

| Placa | Sketch |
|-------|--------|
| ESP32 do **A** | `projeto_A.ino` |
| ESP32 do **B** | `projeto_B.ino` |

### 4. Abra o monitor web

1. Abra `interface_grupo2.html` no Chrome ou Edge (basta dar dois cliques, não precisa de servidor).
2. Clique em **Conectar USB** no card do A e escolha a porta; repita para o B.
3. Os badges ficam verdes: **USB conectado** e **rádio conectado**.

## 🖥️ Interface web de monitoramento

Arquivo único em HTML + JavaScript, sem dependências, comunicando via **Web Serial** a 115200 baud.

| Recurso | Descrição |
|---------|-----------|
| **Status** | Badges de USB e de enlace de rádio para cada ESP32 |
| **Potenciômetro (A)** | Barra e valor em tempo real, mais o estado do LED |
| **Brilho (B)** | Barra do brilho recebido e estado do botão |
| **Controle manual** | Slider que substitui o potenciômetro do A e comanda o brilho do B |
| **Simular botão (B)** | Força *apertado*, *solto* ou volta a usar o botão real |
| **Intervalo de envio** | De 20 a 5000 ms, em cada nó |
| **Injetar erro de CRC** | Corrompe o próximo pacote para demonstrar a detecção |
| **Injetar duplicado** | Reenvia o próximo pacote com a mesma sequência para demonstrar o descarte de duplicados |
| **Estatísticas** | 16 indicadores ao vivo por dispositivo |
| **Estatísticas** | 12 indicadores ao vivo por dispositivo |
| **Log de eventos** | Conexão, timeout, reconexão, CRC, duplicados |
| **Testes por distância** | Tabela de medições com exportação em CSV |

## ⌨️ Comandos seriais

Enviados pela interface ou direto no Monitor Serial (115200 baud, terminador de linha `\n`).

| Comando | Nó | Função |
|:-------:|:--:|--------|
| `s` | A, B | Mostra a tabela de estatísticas |
| `r` | A, B | Zera as estatísticas |
| `e` | A, B | Corrompe o próximo pacote (teste de CRC) |
| `d` | A, B | Reenvia o próximo pacote com a mesma sequência (teste de duplicado) |
| `i<ms>` | A, B | Intervalo de envio (20–5000), ex.: `i200` |
| `p<0-3>` | A, B | Potência do rádio (0=MIN … 3=MAX) |
| `c` | A, B | Modo interface (saída `STAT;` em formato de máquina, 1 s) |
| `h` | A, B | Modo humano (blocos legíveis a cada 3 s) |
| `m<valor>` | A | Valor manual no lugar do potenciômetro (0–4095) |
| `m-1` | A | Volta a usar o potenciômetro |
| `b1` / `b0` | B | Simula botão apertado / solto |
| `b-1` | B | Volta a usar o botão real |

## 📊 Métricas coletadas

| Métrica | Significado |
|---------|-------------|
| **Enviados** | Total de pacotes transmitidos |
| **Com ACK** | Pacotes confirmados pelo outro rádio |
| **Falhas** | Pacotes sem confirmação |
| **Taxa de entrega** | `com ACK ÷ enviados × 100` |
| **Latência (média / mín / máx)** | Tempo da chamada `radio.write()` até o ACK, incluindo retransmissões |
| **Recebidos** | Pacotes válidos recebidos |
| **Perdidos** | Lacunas detectadas pelo número de sequência |
| **Duplicados** | Pacotes com a mesma sequência, descartados |
| **Atrasados** | Pacotes que chegaram fora de ordem, depois de uma sequência mais nova (descartados, mas não contam como perdidos) |
| **Fora do protocolo** | Pacotes com CRC correto mas com origem, tipo ou valor inválidos |
| **Maior seq. de falhas** | Pior sequência de envios seguidos sem ACK |
| **Tempo sem conexão** | Tempo total desconectado, desde a queda até a reconexão |
| **Erros de CRC** | Pacotes rejeitados pelo CRC-8 próprio |
| **Timeouts** | Vezes que o outro nó ficou mais de 1 s em silêncio |
| **Reconexões** | Vezes que o enlace caiu e voltou |

## 📏 Testes de desempenho por distância

1. Posicione os dois ESP32 a uma distância conhecida.
2. Na interface, informe a **distância (m)** e a **duração (s)** (padrão 30 s).
3. Clique em **Rodar teste**: as estatísticas são zeradas, a medição corre pelo tempo definido e a linha é registrada na tabela (uma por dispositivo).
4. Repita variando a distância e/ou a potência (**MIN → MAX**).
5. Clique em **Exportar CSV** para gerar `testes_distancia_grupo2.csv` (separador `;`, decimal com vírgula, pronto para o Excel).

### Resultados

| Distância (m) | Potência | Taxa de entrega (%) | Latência média (ms) | Perdidos | Reconexões |
|:-------------:|:--------:|:-------------------:|:-------------------:|:--------:|:----------:|
| 1 | LOW | | | | |
| 5 | LOW | | | | |
| 10 | LOW | | | | |
| 20 | LOW | | | | |

## 🛠️ Solução de problemas

| Sintoma | Causa provável |
|---------|----------------|
| `radio nao responde no SPI` | Fio solto ou trocado (SCK, MISO, MOSI, CSN), VCC/GND invertidos ou módulo virado. Rode o `diag_radio.ino` |
| Rádio reinicia ou falha ao enviar | Alimentação instável. Use um capacitor de 10 µF perto do módulo |
| `rádio sem conexão` na interface | Os dois ESP32 precisam estar ligados, com mesmo canal e endereços iguais. Aguarde alguns segundos |
| Interface não conecta | Use Chrome ou Edge, feche o Monitor Serial do Arduino IDE (a porta só aceita um programa) |
| Brilho do B não muda | Verifique o potenciômetro no GPIO 34 e se o **controle manual** está desmarcado |

## 👥 Equipe

**Grupo 2** · Comunicação de Dados · UTFPR, campus Apucarana

| Nome | RA |
|------|-------------|
| Arieli Leandro Gutierres | 2669447 |
| Lais Aya Taniguchi | 2562944 |
| Maria Eduarda Cardoso de Oliveira | |
| Queise Elen Santos Santana | 2207257 |
| Rafael Madureira Torres  | 2281422 |

**Professor(a):** Marcelo de Oliveira

---
<div align="center">
<sub>Projeto acadêmico · UTFPR Apucarana</sub>
</div>
