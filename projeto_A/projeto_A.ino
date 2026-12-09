// CODIGO DE TESTE - NAO E O CODIGO FINAL DO PROJETO
// serviu so para validar a montagem e a comunicacao entre A e B

// Projeto Comunicacao de Dados - Grupo 2 - ESP32 A
// A le o potenciometro e manda pro B. Recebe o botao do B e acende o LED.

#include <SPI.h>
#include <RF24.h>

#define PINO_CE  4
#define PINO_CSN 5
#define PINO_POT 34
#define PINO_LED 26

#define MEU_ID   'A'
#define OUTRO_ID 'B'

#define TIPO_POT   1
#define TIPO_BOTAO 2

#define TEMPO_TIMEOUT      1000
#define TEMPO_DESCONECTADO 3000
#define LIMITE_FALHAS      10
#define TEMPO_RECONEXAO    2000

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
uint64_t somaLatencia = 0;
uint32_t latMin = 0xFFFFFFFF;
uint32_t latMax = 0;

uint16_t meuSeq = 0;
uint16_t ultimoSeqRx = 0;
bool primeiroRx = true;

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

int valorManual = -1;
bool corromperProximo = false;
int potAtual = 0;
int ledRemoto = 0;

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
  radio.setRetries(5, 15);
  radio.setPayloadSize(sizeof(Pacote));
  radio.openWritingPipe(enderecoB);
  radio.openReadingPipe(1, enderecoA);
  radio.startListening();
  return true;
}

void resetarEstatisticas() {
  enviados = 0; entregues = 0; falhas = 0;
  recebidos = 0; duplicados = 0; perdidos = 0;
  errosCrc = 0; timeouts = 0; reconexoes = 0; tentativas = 0;
  somaLatencia = 0; latMin = 0xFFFFFFFF; latMax = 0;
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
      Serial.println("EVT;reconectado");
    } else {
      Serial.println("EVT;conectado");
    }
    jaConectou = true;
  }
}

void enviar(uint8_t tipo, uint16_t dado) {
  Pacote p;
  p.origem = MEU_ID;
  p.tipo = tipo;
  p.seq = ++meuSeq;
  p.dado = dado;
  p.crc = calcularCrc((uint8_t*)&p, sizeof(p) - 1);

  // usado pra demonstrar o crc proprio: estraga o dado depois de calcular o crc
  if (corromperProximo) {
    p.dado ^= 0x0101;
    corromperProximo = false;
    Serial.println("EVT;pacote corrompido de proposito");
  }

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
  }
}

void tratarPacote(Pacote &p) {
  if (p.tipo == TIPO_BOTAO) {
    ledRemoto = p.dado ? 1 : 0;
    digitalWrite(PINO_LED, ledRemoto ? HIGH : LOW);
  }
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
    if (p.origem != OUTRO_ID) continue;

    ultimoRx = millis();
    if (emTimeout) {
      emTimeout = false;
      Serial.println("EVT;voltou a receber");
    }

    if (!primeiroRx && p.seq == ultimoSeqRx) {
      duplicados++;
      Serial.println("EVT;pacote duplicado descartado");
      continue;
    }
    if (!primeiroRx) {
      uint16_t dif = p.seq - ultimoSeqRx;
      if (dif > 1 && dif < 1000) perdidos += dif - 1;
    }
    primeiroRx = false;
    ultimoSeqRx = p.seq;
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
    Serial.println("EVT;timeout: nada recebido do B");
  }

  if (conectado && (falhasSeguidas >= LIMITE_FALHAS || agora - ultimoRx > TEMPO_DESCONECTADO)) {
    conectado = false;
    digitalWrite(PINO_LED, LOW);
    ledRemoto = 0;
    Serial.println("EVT;desconectado");
  }

  // tenta reconectar reiniciando o radio
  if (!conectado && agora - ultimaTentativa > TEMPO_RECONEXAO) {
    ultimaTentativa = agora;
    tentativas++;
    if (configurarRadio()) {
      Serial.print("EVT;tentando reconectar (");
      Serial.print(tentativas);
      Serial.println(")");
    } else {
      Serial.println("EVT;radio nao responde no SPI");
    }
  }
}

void mostrarStat() {
  float taxa = 0;
  if (enviados > 0) taxa = entregues * 100.0 / enviados;
  float latMedia = 0;
  if (entregues > 0) latMedia = (float)somaLatencia / entregues;

  Serial.print("STAT;dev=A");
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
  Serial.print(";pot="); Serial.print(potAtual);
  Serial.print(";manual="); Serial.print(valorManual);
  Serial.print(";led="); Serial.print(ledRemoto);
  Serial.print(";int="); Serial.print(intervalo);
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
  Serial.println("======= ESTATISTICAS ESP32 A =======");
  Serial.print("Conectado ............ "); Serial.println(conectado ? "sim" : "nao");
  Serial.print("Pacotes enviados ..... "); Serial.println(enviados);
  Serial.print("Pacotes com ACK ...... "); Serial.println(entregues);
  Serial.print("Falhas de envio ...... "); Serial.println(falhas);
  Serial.print("Taxa de entrega ...... "); Serial.print(taxa, 1); Serial.println(" %");
  Serial.print("Latencia media ....... "); Serial.print(latMedia / 1000.0, 3); Serial.println(" ms");
  Serial.print("Latencia min/max ..... ");
  Serial.print(entregues > 0 ? latMin / 1000.0 : 0, 3); Serial.print(" / ");
  Serial.print(latMax / 1000.0, 3); Serial.println(" ms");
  Serial.print("Pacotes recebidos .... "); Serial.println(recebidos);
  Serial.print("Perdidos (pela seq) .. "); Serial.println(perdidos);
  Serial.print("Taxa de recepcao ..... "); Serial.print(taxaRx, 1); Serial.println(" %");
  Serial.print("Duplicados ........... "); Serial.println(duplicados);
  Serial.print("Erros de CRC proprio . "); Serial.println(errosCrc);
  Serial.print("Timeouts ............. "); Serial.println(timeouts);
  Serial.print("Reconexoes ........... "); Serial.println(reconexoes);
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
  Serial.print("========== ESP32 A | ");
  Serial.print(conectado ? "CONECTADO" : "SEM CONEXAO");
  Serial.print(" | medindo ha ");
  Serial.print((millis() - inicioMedida) / 1000);
  Serial.println(" s ==========");

  Serial.println("ENVIO (A -> B)");
  Serial.print("  Pacotes enviados ........ "); Serial.println(enviados);
  Serial.print("  Entregues (com ACK) ..... "); Serial.println(entregues);
  Serial.print("  Falhas (sem ACK) ........ "); Serial.println(falhas);
  Serial.print("  Taxa de entrega ......... "); Serial.print(taxa, 1); Serial.println(" %");
  Serial.print("  Latencia media .......... "); Serial.print(latMedia / 1000.0, 3); Serial.println(" ms");
  Serial.print("  Latencia min / max ...... ");
  Serial.print(entregues > 0 ? latMin / 1000.0 : 0, 3); Serial.print(" / ");
  Serial.print(latMax / 1000.0, 3); Serial.println(" ms");

  Serial.println("RECEPCAO (B -> A)");
  Serial.print("  Pacotes recebidos ....... "); Serial.println(recebidos);
  Serial.print("  Perdidos (pela seq) ..... "); Serial.println(perdidos);
  Serial.print("  Taxa de recepcao ........ "); Serial.print(taxaRx, 1); Serial.println(" %");
  Serial.print("  Duplicados descartados .. "); Serial.println(duplicados);
  Serial.print("  Erros de CRC proprio .... "); Serial.println(errosCrc);

  Serial.println("CONEXAO");
  Serial.print("  Timeouts ................ "); Serial.println(timeouts);
  Serial.print("  Reconexoes .............. "); Serial.println(reconexoes);

  Serial.print("Potenciometro: "); Serial.print(potAtual);
  Serial.print("   |   LED (botao do B): "); Serial.println(ledRemoto ? "aceso" : "apagado");
  Serial.println("(comandos: r = zerar, s = tabela, e = erro de CRC)");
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
        else if (cmd == 'm') {
          if (valor >= -1 && valor <= 4095) valorManual = valor;
          Serial.print("EVT;valor manual = "); Serial.println(valorManual);
        }
        linha = "";
      }
    } else {
      linha += c;
    }
  }
}

int lerPot() {
  int soma = 0;
  for (int i = 0; i < 4; i++) soma += analogRead(PINO_POT);
  return soma / 4;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(PINO_LED, OUTPUT);
  digitalWrite(PINO_LED, LOW);

  Serial.println();
  Serial.println("EVT;ESP32 A iniciando");
  if (configurarRadio()) Serial.println("EVT;radio ok");
  else Serial.println("EVT;radio nao responde no SPI");
  Serial.println("EVT;comandos: s=estatisticas r=zerar e=corromper i<ms> p<0-3> m<valor> m-1");
}

void loop() {
  lerComando();
  receber();

  unsigned long agora = millis();
  unsigned long esperar = conectado ? intervalo : 500;
  if (agora - ultimoEnvio >= esperar) {
    ultimoEnvio = agora;
    potAtual = lerPot();
    int valor = potAtual;
    if (valorManual >= 0) valor = valorManual;
    enviar(TIPO_POT, valor);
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
