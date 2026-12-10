// CODIGO DE TESTE - NAO E O CODIGO FINAL DO PROJETO
// serviu so para validar a montagem e a comunicacao entre A e B

// Projeto Comunicacao de Dados - Grupo 2 - ESP32 B
// B le o botao e manda pro A. Recebe o potenciometro do A e controla o brilho do LED.

#include <SPI.h>
#include <RF24.h>

#define PINO_CE  4
#define PINO_CSN 5
#define PINO_BOTAO 27
#define PINO_LED 26

#define MEU_ID   'B'
#define OUTRO_ID 'A'

#define TIPO_POT   1
#define TIPO_BOTAO 2

#define TEMPO_TIMEOUT      1000
#define TEMPO_DESCONECTADO 3000
#define LIMITE_FALHAS      10
#define TEMPO_RECONEXAO    2000

// controle de sequencia
#define JANELA_SEQ   32    // guarda quais das ultimas 32 sequencias ja chegaram
#define LIMITE_SALTO 1000  // salto maior que isso = o outro no reiniciou

#define SEQ_NOVO      0
#define SEQ_DUPLICADO 1
#define SEQ_ATRASADO  2

RF24 radio(PINO_CE, PINO_CSN);

const byte enderecoA[6] = "GRP2A";
const byte enderecoB[6] = "GRP2B";

// protocolo: origem, tipo, sequencia, dado e crc8 proprio
struct Pacote {
  uint8_t origem;
  uint8_t tipo;
  uint16_t seq;
  uint16_t dado;
  uint8_t crc;
} __attribute__((packed));

// estatisticas
uint32_t enviados = 0;
uint32_t entregues = 0;
uint32_t falhas = 0;
uint32_t recebidos = 0;
uint32_t duplicados = 0;
uint32_t perdidos = 0;
uint32_t errosCrc = 0;
uint32_t timeouts = 0;
uint32_t reconexoes = 0;
uint32_t tentativas = 0;
uint32_t atrasados = 0;          // chegaram depois de uma sequencia mais nova
uint32_t invalidos = 0;          // passaram no crc mas com campos fora do protocolo
uint32_t ressincs = 0;           // vezes que a sequencia do outro no recomecou
uint32_t maxFalhasSeguidas = 0;  // pior sequencia de falhas de envio
uint32_t tempoSemConexao = 0;    // ms acumulados desconectado
uint32_t tentativasQueda = 0;    // tentativas de reconexao na queda atual
unsigned long inicioQueda = 0;
uint64_t somaLatencia = 0;
uint32_t latMin = 0xFFFFFFFF;
uint32_t latMax = 0;

uint16_t meuSeq = 0;
uint16_t ultimoSeqRx = 0;
bool primeiroRx = true;
uint32_t janelaRx = 0;  // bit i = recebeu a sequencia (ultimoSeqRx - i)

bool conectado = false;
bool jaConectou = false;
bool emTimeout = false;
int falhasSeguidas = 0;
unsigned long ultimoRx = 0;
unsigned long ultimaTentativa = 0;

unsigned long intervalo = 100;
unsigned long ultimoEnvio = 0;
unsigned long ultimoStat = 0;
int nivelPA = 1;

int botaoForcado = -1;
bool corromperProximo = false;
bool duplicarProximo = false;
Pacote ultimoEnviado;
bool temUltimo = false;
int botaoAtual = 0;
int estadoAnterior = 0;
unsigned long ultimoBotao = 0;
int brilho = 0;

String linha = "";
bool modoInterface = false;
unsigned long inicioMedida = 0;

uint8_t calcularCrc(uint8_t *dados, int tam) {
  uint8_t crc = 0;
  for (int i = 0; i < tam; i++) {
    crc ^= dados[i];
    for (int j = 0; j < 8; j++) {
      if (crc & 0x80) crc = (crc << 1) ^ 0x07;
      else crc = crc << 1;
    }
  }
  return crc;
}

bool configurarRadio() {
  if (!radio.begin()) return false;
  if (!radio.isChipConnected()) return false;
  radio.setChannel(30);
  radio.setPALevel(nivelPA);
  radio.setDataRate(RF24_1MBPS);
  radio.setCRCLength(RF24_CRC_16);
  radio.setAutoAck(true);
  radio.setRetries(7, 15);
  radio.setPayloadSize(sizeof(Pacote));
  radio.openWritingPipe(enderecoA);
  radio.openReadingPipe(1, enderecoB);
  radio.startListening();
  return true;
}

void resetarEstatisticas() {
  enviados = 0; entregues = 0; falhas = 0;
  recebidos = 0; duplicados = 0; perdidos = 0;
  errosCrc = 0; timeouts = 0; reconexoes = 0; tentativas = 0;
  somaLatencia = 0; latMin = 0xFFFFFFFF; latMax = 0;
  atrasados = 0; invalidos = 0; ressincs = 0;
  maxFalhasSeguidas = 0; tempoSemConexao = 0;
  if (!conectado) inicioQueda = millis();
  inicioMedida = millis();
  Serial.println("EVT;estatisticas zeradas");
}

void marcarConectado() {
  falhasSeguidas = 0;
  if (!conectado) {
    conectado = true;
    ultimoRx = millis();
    emTimeout = false;
    if (jaConectou) {
      reconexoes++;
      uint32_t queda = millis() - inicioQueda;
      tempoSemConexao += queda;
      Serial.print("EVT;reconectado apos ");
      Serial.print(queda);
      Serial.print(" ms (");
      Serial.print(tentativasQueda);
      Serial.println(" tentativas)");
    } else {
      Serial.println("EVT;conectado");
    }
    jaConectou = true;
    tentativasQueda = 0;
  }
}

// manda um pacote pronto e atualiza as estatisticas de envio
bool transmitir(Pacote &p) {
  radio.stopListening();
  unsigned long t0 = micros();
  bool ok = radio.write(&p, sizeof(p));
  unsigned long lat = micros() - t0;
  radio.startListening();

  enviados++;
  if (ok) {
    entregues++;
    somaLatencia += lat;
    if (lat < latMin) latMin = lat;
    if (lat > latMax) latMax = lat;
    marcarConectado();
  } else {
    falhas++;
    falhasSeguidas++;
    if ((uint32_t)falhasSeguidas > maxFalhasSeguidas) maxFalhasSeguidas = falhasSeguidas;
    if (falhasSeguidas == LIMITE_FALHAS) {
      Serial.print("EVT;");
      Serial.print(LIMITE_FALHAS);
      Serial.println(" falhas de envio seguidas");
    }
  }
  return ok;
}

void enviar(uint8_t tipo, uint16_t dado) {
  Pacote p;
  p.origem = MEU_ID;
  p.tipo = tipo;
  p.seq = ++meuSeq;
  p.dado = dado;
  p.crc = calcularCrc((uint8_t*)&p, sizeof(p) - 1);
  ultimoEnviado = p;
  temUltimo = true;

  // usado pra demonstrar o crc proprio: estraga o dado depois de calcular o crc
  if (corromperProximo) {
    p.dado ^= 0x0101;
    corromperProximo = false;
    Serial.println("EVT;pacote corrompido de proposito");
  }

  transmitir(p);

  // usado pra demonstrar a deteccao de duplicados: reenvia o mesmo pacote (mesma seq)
  if (duplicarProximo) {
    duplicarProximo = false;
    Serial.println("EVT;pacote reenviado com a mesma sequencia de proposito");
    transmitir(ultimoEnviado);
  }
}

void tratarPacote(Pacote &p) {
  if (p.tipo == TIPO_POT) {
    int v = p.dado;
    if (v > 4095) v = 4095;
    brilho = v / 16;
    analogWrite(PINO_LED, brilho);
  }
}

// segunda verificacao propria: os campos tem que fazer sentido no protocolo
bool pacoteValido(Pacote &p) {
  if (p.origem != OUTRO_ID) return false;
  if (p.tipo == TIPO_POT) return p.dado <= 4095;
  if (p.tipo == TIPO_BOTAO) return p.dado <= 1;
  return false;
}

// decide se a sequencia e nova, repetida ou atrasada
int classificarSeq(uint16_t seq) {
  if (primeiroRx) {
    primeiroRx = false;
    ultimoSeqRx = seq;
    janelaRx = 1;
    return SEQ_NOVO;
  }

  int16_t dif = (int16_t)(uint16_t)(seq - ultimoSeqRx);  // conta certo mesmo quando a seq passa de 65535 para 0

  if (dif == 0) return SEQ_DUPLICADO;

  if (dif > 0 && dif < LIMITE_SALTO) {
    perdidos += dif - 1;
    if (dif >= JANELA_SEQ) janelaRx = 1;
    else janelaRx = (janelaRx << dif) | 1;
    ultimoSeqRx = seq;
    return SEQ_NOVO;
  }

  if (dif < 0 && -dif < JANELA_SEQ) {
    uint32_t bit = 1UL << (-dif);
    if (janelaRx & bit) return SEQ_DUPLICADO;
    // nao era repetido: tinha sido contado como perdido e chegou fora de ordem
    janelaRx |= bit;
    if (perdidos > 0) perdidos--;
    return SEQ_ATRASADO;
  }

  // salto grande: o outro no reiniciou ou ficou muito tempo fora
  ressincs++;
  Serial.println("EVT;sequencia ressincronizada (o outro no reiniciou?)");
  ultimoSeqRx = seq;
  janelaRx = 1;
  return SEQ_NOVO;
}

void receber() {
  while (radio.available()) {
    Pacote p;
    radio.read(&p, sizeof(p));

    if (calcularCrc((uint8_t*)&p, sizeof(p) - 1) != p.crc) {
      errosCrc++;
      Serial.println("EVT;erro de crc detectado, pacote descartado");
      continue;
    }
    if (!pacoteValido(p)) {
      invalidos++;
      Serial.println("EVT;pacote fora do protocolo descartado");
      continue;
    }

    ultimoRx = millis();
    if (emTimeout) {
      emTimeout = false;
      Serial.println("EVT;voltou a receber");
    }

    int tipoSeq = classificarSeq(p.seq);
    if (tipoSeq == SEQ_DUPLICADO) {
      duplicados++;
      Serial.print("EVT;pacote duplicado descartado (seq ");
      Serial.print(p.seq);
      Serial.println(")");
      continue;
    }
    if (tipoSeq == SEQ_ATRASADO) {
      // o dado e velho, nao aplica no LED
      atrasados++;
      Serial.println("EVT;pacote atrasado descartado");
      continue;
    }

    recebidos++;
    marcarConectado();
    tratarPacote(p);
  }
}

void verificarConexao() {
  unsigned long agora = millis();

  if (conectado && !emTimeout && agora - ultimoRx > TEMPO_TIMEOUT) {
    emTimeout = true;
    timeouts++;
    Serial.println("EVT;timeout: nada recebido do A");
  }

  if (conectado && (falhasSeguidas >= LIMITE_FALHAS || agora - ultimoRx > TEMPO_DESCONECTADO)) {
    conectado = false;
    brilho = 0;
    analogWrite(PINO_LED, 0);
    inicioQueda = agora;
    tentativasQueda = 0;
    primeiroRx = true;  // depois de voltar, comeca a contar a sequencia de novo
    if (falhasSeguidas >= LIMITE_FALHAS) Serial.println("EVT;desconectado (falhas de envio seguidas)");
    else Serial.println("EVT;desconectado (3 s sem receber)");
  }

  // tenta reconectar reiniciando o radio
  if (!conectado && agora - ultimaTentativa > TEMPO_RECONEXAO) {
    ultimaTentativa = agora;
    if (!jaConectou) {
      // ainda nao achou o outro no: so reconfigura o radio, nao conta como reconexao
      if (!configurarRadio()) Serial.println("EVT;radio nao responde no SPI");
      return;
    }
    tentativas++;
    tentativasQueda++;
    if (configurarRadio()) {
      Serial.print("EVT;tentando reconectar (tentativa ");
      Serial.print(tentativasQueda);
      Serial.println(")");
    } else {
      Serial.println("EVT;radio nao responde no SPI");
    }
  }
}

// tempo total sem conexao, contando a queda atual se estiver desconectado
uint32_t semConexaoAgora() {
  uint32_t t = tempoSemConexao;
  if (!conectado && jaConectou) t += millis() - inicioQueda;
  return t;
}

void mostrarStat() {
  float taxa = 0;
  if (enviados > 0) taxa = entregues * 100.0 / enviados;
  float latMedia = 0;
  if (entregues > 0) latMedia = (float)somaLatencia / entregues;

  Serial.print("STAT;dev=B");
  Serial.print(";con="); Serial.print(conectado ? 1 : 0);
  Serial.print(";env="); Serial.print(enviados);
  Serial.print(";ok="); Serial.print(entregues);
  Serial.print(";falha="); Serial.print(falhas);
  Serial.print(";taxa="); Serial.print(taxa, 1);
  Serial.print(";lat="); Serial.print(latMedia, 0);
  Serial.print(";latmin="); Serial.print(entregues > 0 ? latMin : 0);
  Serial.print(";latmax="); Serial.print(latMax);
  Serial.print(";rx="); Serial.print(recebidos);
  Serial.print(";dup="); Serial.print(duplicados);
  Serial.print(";perd="); Serial.print(perdidos);
  Serial.print(";crc="); Serial.print(errosCrc);
  Serial.print(";tmo="); Serial.print(timeouts);
  Serial.print(";rec="); Serial.print(reconexoes);
  Serial.print(";botao="); Serial.print(botaoAtual);
  Serial.print(";forcado="); Serial.print(botaoForcado);
  Serial.print(";brilho="); Serial.print(brilho);
  Serial.print(";int="); Serial.print(intervalo);
  Serial.print(";atr="); Serial.print(atrasados);
  Serial.print(";inv="); Serial.print(invalidos);
  Serial.print(";ress="); Serial.print(ressincs);
  Serial.print(";fseq="); Serial.print(falhasSeguidas);
  Serial.print(";fmax="); Serial.print(maxFalhasSeguidas);
  Serial.print(";tent="); Serial.print(tentativas);
  Serial.print(";semcon="); Serial.print(semConexaoAgora());
  Serial.print(";pa="); Serial.println(nivelPA);
}

void mostrarTabela() {
  float taxa = 0;
  if (enviados > 0) taxa = entregues * 100.0 / enviados;
  float latMedia = 0;
  if (entregues > 0) latMedia = (float)somaLatencia / entregues;
  uint32_t esperados = recebidos + perdidos;
  float taxaRx = 0;
  if (esperados > 0) taxaRx = recebidos * 100.0 / esperados;

  Serial.println();
  Serial.println("======= ESTATISTICAS ESP32 B =======");
  Serial.print("Conectado ............ "); Serial.println(conectado ? "sim" : "nao");
  Serial.print("Pacotes enviados ..... "); Serial.println(enviados);
  Serial.print("Pacotes com ACK ...... "); Serial.println(entregues);
  Serial.print("Falhas de envio ...... "); Serial.println(falhas);
  Serial.print("Maior seq. de falhas . "); Serial.println(maxFalhasSeguidas);
  Serial.print("Taxa de entrega ...... "); Serial.print(taxa, 1); Serial.println(" %");
  Serial.print("Latencia media ....... "); Serial.print(latMedia / 1000.0, 3); Serial.println(" ms");
  Serial.print("Latencia min/max ..... ");
  Serial.print(entregues > 0 ? latMin / 1000.0 : 0, 3); Serial.print(" / ");
  Serial.print(latMax / 1000.0, 3); Serial.println(" ms");
  Serial.print("Pacotes recebidos .... "); Serial.println(recebidos);
  Serial.print("Perdidos (pela seq) .. "); Serial.println(perdidos);
  Serial.print("Taxa de recepcao ..... "); Serial.print(taxaRx, 1); Serial.println(" %");
  Serial.print("Duplicados ........... "); Serial.println(duplicados);
  Serial.print("Atrasados ............ "); Serial.println(atrasados);
  Serial.print("Fora do protocolo .... "); Serial.println(invalidos);
  Serial.print("Ressincronizacoes .... "); Serial.println(ressincs);
  Serial.print("Erros de CRC proprio . "); Serial.println(errosCrc);
  Serial.print("Timeouts ............. "); Serial.println(timeouts);
  Serial.print("Reconexoes ........... "); Serial.println(reconexoes);
  Serial.print("Tentativas ........... "); Serial.println(tentativas);
  Serial.print("Tempo sem conexao .... "); Serial.print(semConexaoAgora() / 1000.0, 1); Serial.println(" s");
  Serial.println("====================================");
  Serial.println();
}


void mostrarBloco() {
  float taxa = 0;
  if (enviados > 0) taxa = entregues * 100.0 / enviados;
  float latMedia = 0;
  if (entregues > 0) latMedia = (float)somaLatencia / entregues;
  uint32_t esperados = recebidos + perdidos;
  float taxaRx = 0;
  if (esperados > 0) taxaRx = recebidos * 100.0 / esperados;

  Serial.println();
  Serial.print("========== ESP32 B | ");
  Serial.print(conectado ? "CONECTADO" : "SEM CONEXAO");
  Serial.print(" | medindo ha ");
  Serial.print((millis() - inicioMedida) / 1000);
  Serial.println(" s ==========");

  Serial.println("ENVIO (B -> A)");
  Serial.print("  Pacotes enviados ........ "); Serial.println(enviados);
  Serial.print("  Entregues (com ACK) ..... "); Serial.println(entregues);
  Serial.print("  Falhas (sem ACK) ........ "); Serial.println(falhas);
  Serial.print("  Maior seq. de falhas .... "); Serial.println(maxFalhasSeguidas);
  Serial.print("  Taxa de entrega ......... "); Serial.print(taxa, 1); Serial.println(" %");
  Serial.print("  Latencia media .......... "); Serial.print(latMedia / 1000.0, 3); Serial.println(" ms");
  Serial.print("  Latencia min / max ...... ");
  Serial.print(entregues > 0 ? latMin / 1000.0 : 0, 3); Serial.print(" / ");
  Serial.print(latMax / 1000.0, 3); Serial.println(" ms");

  Serial.println("RECEPCAO (A -> B)");
  Serial.print("  Pacotes recebidos ....... "); Serial.println(recebidos);
  Serial.print("  Perdidos (pela seq) ..... "); Serial.println(perdidos);
  Serial.print("  Taxa de recepcao ........ "); Serial.print(taxaRx, 1); Serial.println(" %");
  Serial.print("  Duplicados descartados .. "); Serial.println(duplicados);
  Serial.print("  Atrasados descartados ... "); Serial.println(atrasados);
  Serial.print("  Fora do protocolo ....... "); Serial.println(invalidos);
  Serial.print("  Erros de CRC proprio .... "); Serial.println(errosCrc);

  Serial.println("CONEXAO");
  Serial.print("  Timeouts ................ "); Serial.println(timeouts);
  Serial.print("  Reconexoes .............. "); Serial.println(reconexoes);
  Serial.print("  Tempo sem conexao ....... "); Serial.print(semConexaoAgora() / 1000.0, 1); Serial.println(" s");

  Serial.print("Botao: "); Serial.print(botaoAtual ? "apertado" : "solto");
  Serial.print("   |   Brilho do LED (pot do A): "); Serial.print(brilho); Serial.println(" de 255");
  Serial.println("(comandos: r = zerar, s = tabela, e = erro de CRC, d = duplicado)");
}

// comandos pelo serial (usados pela interface)
void lerComando() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (linha.length() > 0) {
        char cmd = linha.charAt(0);
        int valor = linha.substring(1).toInt();

        if (cmd == 'r') resetarEstatisticas();
        else if (cmd == 'c') modoInterface = true;
        else if (cmd == 'h') modoInterface = false;
        else if (cmd == 's') mostrarTabela();
        else if (cmd == 'e') corromperProximo = true;
        else if (cmd == 'd') duplicarProximo = true;
        else if (cmd == 'i') {
          if (valor >= 20 && valor <= 5000) intervalo = valor;
          Serial.print("EVT;intervalo = "); Serial.println(intervalo);
        }
        else if (cmd == 'p') {
          if (valor >= 0 && valor <= 3) {
            nivelPA = valor;
            radio.setPALevel(nivelPA);
          }
          Serial.print("EVT;potencia = "); Serial.println(nivelPA);
        }
        else if (cmd == 'b') {
          if (valor >= -1 && valor <= 1) botaoForcado = valor;
          Serial.print("EVT;botao forcado = "); Serial.println(botaoForcado);
        }
        linha = "";
      }
    } else {
      linha += c;
    }
  }
}

int lerBotao() {
  if (botaoForcado >= 0) return botaoForcado;
  // INPUT_PULLUP: apertado = LOW
  if (digitalRead(PINO_BOTAO) == LOW) return 1;
  return 0;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PINO_BOTAO, INPUT_PULLUP);
  pinMode(PINO_LED, OUTPUT);
  analogWrite(PINO_LED, 0);

  Serial.println();
  Serial.println("EVT;ESP32 B iniciando");
  if (configurarRadio()) Serial.println("EVT;radio ok");
  else Serial.println("EVT;radio nao responde no SPI");
  Serial.println("EVT;comandos: s=estatisticas r=zerar e=corromper d=duplicar i<ms> p<0-3> b1 b0 b-1");
}

void loop() {
  lerComando();
  receber();

  unsigned long agora = millis();

  // debounce simples de 30 ms
  bool mudou = false;
  if (agora - ultimoBotao >= 30) {
    ultimoBotao = agora;
    botaoAtual = lerBotao();
    if (botaoAtual != estadoAnterior) {
      estadoAnterior = botaoAtual;
      mudou = true;
    }
  }

  // manda na hora quando o botao muda e tambem de tempos em tempos
  unsigned long esperar = conectado ? intervalo : 500;
  if (mudou || agora - ultimoEnvio >= esperar) {
    ultimoEnvio = agora;
    enviar(TIPO_BOTAO, botaoAtual);
  }

  receber();
  verificarConexao();

  if (modoInterface && agora - ultimoStat >= 1000) {
    ultimoStat = agora;
    mostrarStat();
  }
  if (!modoInterface && agora - ultimoStat >= 3000) {
    ultimoStat = agora;
    mostrarBloco();
  }
}
