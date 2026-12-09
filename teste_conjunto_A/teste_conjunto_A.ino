#include <SPI.h>
#include <RF24.h>

#define PINO_CE  4
#define PINO_CSN 5
#define PINO_POT 34
#define PINO_LED 26

RF24 radio(PINO_CE, PINO_CSN);

const byte enderecoA[6] = "GRP2A";
const byte enderecoB[6] = "GRP2B";

struct Pacote {
  uint16_t seq;
  uint16_t valor;
};

uint16_t seq = 0;
unsigned long ultimoPot = 0;
unsigned long ultimoRadio = 0;

bool spiOk = false;
int enviosOk = 0;
int enviosCeRuim = 0;
int potMin = 4095;
int potMax = 0;
bool resumoMostrado = false;

void mostrarResumo() {
  Serial.println();
  Serial.println("=================================");
  Serial.println("         RESUMO DO TESTE A       ");
  Serial.println("=================================");

  if (spiOk) Serial.println("Radio SPI ........ OK");
  else Serial.println("Radio SPI ........ ERRO (3V3, GND, CSN, SCK, MOSI, MISO)");

  if (!spiOk) Serial.println("Radio CE ......... nao testado");
  else if (enviosOk > 0 && enviosCeRuim == 0) Serial.println("Radio CE ......... OK");
  else Serial.println("Radio CE ......... ERRO (fio do D4 ate o CE)");

  if (potMin < 200 && potMax > 3900) Serial.println("Potenciometro .... OK");
  else Serial.println("Potenciometro .... ERRO (pino do meio no D34, pontas no 3V3 e GND)");

  Serial.println("LED .............. voce confere: piscou 3x e o brilho seguiu o pot?");
  Serial.println("=================================");
  Serial.println("Se tudo deu OK, o conjunto A esta pronto. Pode montar o B.");
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println();
  Serial.println("===== TESTE CONJUNTO A =====");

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
    radio.openWritingPipe(enderecoB);
    radio.openReadingPipe(1, enderecoA);
    radio.stopListening();

    if (radio.getChannel() == 30) {
      spiOk = true;
      Serial.println("  [OK] radio respondeu no SPI (canal 30)");
    }
  }
  if (!spiOk) {
    Serial.println("  [ERRO] radio nao respondeu no SPI");
  }

  Serial.println();
  Serial.println("AGORA: gire o potenciometro devagar de uma ponta ate a outra");
  Serial.println("O resumo aparece sozinho quando o teste terminar");
  Serial.println();
}

void loop() {
  if (millis() - ultimoPot >= 300) {
    ultimoPot = millis();
    int pot = analogRead(PINO_POT);
    analogWrite(PINO_LED, pot / 16);

    if (pot < potMin) potMin = pot;
    if (pot > potMax) potMax = pot;

    if (!resumoMostrado) {
      Serial.print("Pot: ");
      Serial.print(pot);
      Serial.print("  (menor ");
      Serial.print(potMin);
      Serial.print(" / maior ");
      Serial.print(potMax);
      Serial.println(")");
    }
  }

  if (spiOk && !resumoMostrado && millis() - ultimoRadio >= 2000) {
    ultimoRadio = millis();

    Pacote p;
    p.seq = ++seq;
    p.valor = analogRead(PINO_POT);

    unsigned long t0 = millis();
    bool ok = radio.write(&p, sizeof(p));
    unsigned long tempo = millis() - t0;
    int tentativas = radio.getARC();

    if (tempo > 90) {
      enviosCeRuim++;
      Serial.println(">> Envio: radio nao transmitiu (CE?)");
    } else if (!ok && tentativas == 15) {
      enviosOk++;
      Serial.println(">> Envio: radio transmitiu (sem resposta, normal sem o B)");
    } else {
      Serial.print(">> Envio: resultado estranho ok=");
      Serial.print(ok);
      Serial.print(" tentativas=");
      Serial.print(tentativas);
      Serial.print(" tempo=");
      Serial.println(tempo);
    }
  }

  bool potTerminou = (potMin < 200 && potMax > 3900);
  bool radioTerminou = (!spiOk || seq >= 5);

  if (!resumoMostrado && ((potTerminou && radioTerminou) || millis() > 40000)) {
    mostrarResumo();
    resumoMostrado = true;
  }
}
