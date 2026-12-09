#include <SPI.h>
#include <RF24.h>

#define PINO_CE    4
#define PINO_CSN   5
#define PINO_BOTAO 27
#define PINO_LED   26

RF24 radio(PINO_CE, PINO_CSN);

const byte enderecoA[6] = "GRP2A";
const byte enderecoB[6] = "GRP2B";

struct Pacote {
  uint16_t seq;
  uint16_t valor;
};

uint16_t seq = 0;
unsigned long ultimoBotao = 0;
unsigned long ultimoRadio = 0;

bool spiOk = false;
int enviosOk = 0;
int enviosCeRuim = 0;
int estadoAnterior = HIGH;
int apertos = 0;
int soltos = 0;
bool comecouApertado = false;
bool resumoMostrado = false;

void mostrarResumo() {
  Serial.println();
  Serial.println("=================================");
  Serial.println("         RESUMO DO TESTE B       ");
  Serial.println("=================================");

  if (spiOk) Serial.println("Radio SPI ........ OK");
  else Serial.println("Radio SPI ........ ERRO (3V3, GND, CSN, SCK, MOSI, MISO)");

  if (!spiOk) Serial.println("Radio CE ......... nao testado");
  else if (enviosOk > 0 && enviosCeRuim == 0) Serial.println("Radio CE ......... OK");
  else Serial.println("Radio CE ......... ERRO (fio do D4 ate o CE)");

  if (comecouApertado) Serial.println("Botao ............ ERRO (le apertado sem apertar: pernas erradas, use a diagonal)");
  else if (apertos >= 2 && soltos >= 2) Serial.println("Botao ............ OK");
  else Serial.println("Botao ............ ERRO (nao detectou: confira D27 -> a25 e a perna da diagonal no GND)");

  Serial.println("LED .............. voce confere: piscou 3x e acendeu ao apertar o botao?");
  Serial.println("=================================");
  Serial.println("Se tudo deu OK, o conjunto B esta pronto.");
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("===== TESTE CONJUNTO B =====");

  pinMode(PINO_BOTAO, INPUT_PULLUP);
  pinMode(PINO_LED, OUTPUT);

  Serial.println("Olhe o LED: ele deve piscar 3 vezes agora");
  for (int i = 0; i < 3; i++) {
    digitalWrite(PINO_LED, HIGH);
    delay(400);
    digitalWrite(PINO_LED, LOW);
    delay(400);
  }

  Serial.println("Testando o radio...");
  if (radio.begin() && radio.isChipConnected()) {
    radio.setChannel(30);
    radio.setPALevel(RF24_PA_LOW);
    radio.setDataRate(RF24_1MBPS);
    radio.setAutoAck(true);
    radio.setRetries(5, 15);
    radio.openWritingPipe(enderecoA);
    radio.openReadingPipe(1, enderecoB);
    radio.stopListening();

    if (radio.getChannel() == 30) {
      spiOk = true;
      Serial.println("  [OK] radio respondeu no SPI (canal 30)");
    }
  }
  if (!spiOk) {
    Serial.println("  [ERRO] radio nao respondeu no SPI");
  }

  if (digitalRead(PINO_BOTAO) == LOW) {
    comecouApertado = true;
    Serial.println("  [ATENCAO] o botao ja esta lendo APERTADO sem voce apertar");
  }
  estadoAnterior = digitalRead(PINO_BOTAO);

  Serial.println();
  Serial.println("AGORA: aperte e solte o botao umas 3 vezes");
  Serial.println("O resumo aparece sozinho quando o teste terminar");
  Serial.println();
}

void loop() {
  if (millis() - ultimoBotao >= 30) {
    ultimoBotao = millis();
    int estado = digitalRead(PINO_BOTAO);

    if (estado == LOW) digitalWrite(PINO_LED, HIGH);
    else digitalWrite(PINO_LED, LOW);

    if (estado != estadoAnterior && !resumoMostrado) {
      if (estado == LOW) {
        apertos++;
        Serial.print("Botao: APERTADO (");
        Serial.print(apertos);
        Serial.println(")");
      } else {
        soltos++;
        Serial.println("Botao: solto");
      }
    }
    estadoAnterior = estado;
  }

  if (spiOk && !resumoMostrado && millis() - ultimoRadio >= 2000) {
    ultimoRadio = millis();

    Pacote p;
    p.seq = ++seq;
    p.valor = digitalRead(PINO_BOTAO);

    unsigned long t0 = millis();
    bool ok = radio.write(&p, sizeof(p));
    unsigned long tempo = millis() - t0;
    int tentativas = radio.getARC();

    if (tempo > 90) {
      enviosCeRuim++;
      Serial.println(">> Envio: radio nao transmitiu (CE?)");
    } else if (!ok && tentativas == 15) {
      enviosOk++;
      Serial.println(">> Envio: radio transmitiu (sem resposta, normal sem o A ligado)");
    } else if (ok) {
      enviosOk++;
      Serial.println(">> Envio: o A respondeu! (o A esta ligado com algum codigo de receptor)");
    } else {
      Serial.print(">> Envio: resultado estranho ok=");
      Serial.print(ok);
      Serial.print(" tentativas=");
      Serial.print(tentativas);
      Serial.print(" tempo=");
      Serial.println(tempo);
    }
  }

  bool botaoTerminou = (apertos >= 3 && soltos >= 3);
  bool radioTerminou = (!spiOk || seq >= 5);

  if (!resumoMostrado && ((botaoTerminou && radioTerminou) || millis() > 60000)) {
    mostrarResumo();
    resumoMostrado = true;
  }
}
