#include <SPI.h>

#define PINO_CE   4
#define PINO_CSN  5
#define PINO_SCK  18
#define PINO_MISO 19
#define PINO_MOSI 23

byte lerReg(byte reg) {
  digitalWrite(PINO_CSN, LOW);
  SPI.transfer(reg & 0x1F);
  byte v = SPI.transfer(0xFF);
  digitalWrite(PINO_CSN, HIGH);
  return v;
}

void escreverReg(byte reg, byte valor) {
  digitalWrite(PINO_CSN, LOW);
  SPI.transfer(0x20 | (reg & 0x1F));
  SPI.transfer(valor);
  digitalWrite(PINO_CSN, HIGH);
}

void testar() {
  Serial.println();
  Serial.println("===== DIAGNOSTICO DO RADIO =====");

  // com CSN em baixo o radio tem que segurar o MISO
  // se o MISO segue o pullup/pulldown, ninguem esta segurando (fio solto)
  SPI.end();
  pinMode(PINO_CSN, OUTPUT);
  digitalWrite(PINO_CSN, LOW);
  pinMode(PINO_MISO, INPUT_PULLUP);
  delay(5);
  int comPullup = digitalRead(PINO_MISO);
  pinMode(PINO_MISO, INPUT_PULLDOWN);
  delay(5);
  int comPulldown = digitalRead(PINO_MISO);
  pinMode(PINO_MISO, INPUT);
  digitalWrite(PINO_CSN, HIGH);
  bool misoSolto = (comPullup == 1 && comPulldown == 0);

  SPI.begin(PINO_SCK, PINO_MISO, PINO_MOSI, PINO_CSN);
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));

  byte config = lerReg(0x00);
  byte aw = lerReg(0x03);
  byte canal = lerReg(0x05);

  escreverReg(0x05, 30);
  byte canalNovo = lerReg(0x05);
  escreverReg(0x05, 0x02);

  SPI.endTransaction();

  Serial.print("CONFIG=0x"); Serial.print(config, HEX);
  Serial.print("  SETUP_AW=0x"); Serial.print(aw, HEX);
  Serial.print("  RF_CH=0x"); Serial.print(canal, HEX);
  Serial.print("  RF_CH depois de gravar 30="); Serial.println(canalNovo);
  Serial.print("MISO com CSN em baixo: ");
  if (misoSolto) Serial.println("solto (ninguem responde)");
  else Serial.println("o radio esta segurando o fio");
  Serial.println();

  Serial.println("RESULTADO:");
  if (aw >= 1 && aw <= 3 && canalNovo == 30) {
    Serial.println("  [OK] o radio responde certinho no SPI!");
    Serial.println("  Pode voltar pro teste_conjunto_A.");
  } else if (aw >= 1 && aw <= 3 && canalNovo != 30) {
    Serial.println("  Le mas nao grava: problema no MOSI (D23 -> a11, e11 -> MOSI)");
  } else if (misoSolto) {
    Serial.println("  O radio nao responde no MISO. Um destes esta errado:");
    Serial.println("  - MISO: D19 -> a13, e13 -> MISO");
    Serial.println("  - CSN: D5 -> a7, e7 -> CSN");
    Serial.println("  - alimentacao: e1 -> VCC, e3 -> GND, ou o radio virado");
  } else if (config == 0x00 && aw == 0x00) {
    Serial.println("  Tudo lido como 0: radio sem alimentacao ou VCC/GND trocados.");
    Serial.println("  Confira e1 -> VCC e e3 -> GND e a orientacao do radio (antena a direita)");
    Serial.println("  Tambem pode ser MISO encostando no GND");
  } else if (config == 0xFF && aw == 0xFF) {
    Serial.println("  O radio responde mas so devolve 0xFF: confira SCK (D18 -> a9, e9 -> SCK)");
  } else {
    Serial.println("  Valores misturados: algum fio com mau contato ou SCK/MOSI trocados.");
    Serial.println("  Aperte bem os jumpers no radio e confira SCK (e9) e MOSI (e11)");
  }
  Serial.println("Repetindo em 5 segundos...");
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  pinMode(PINO_CE, OUTPUT);
  digitalWrite(PINO_CE, LOW);
  pinMode(PINO_CSN, OUTPUT);
  digitalWrite(PINO_CSN, HIGH);
  delay(100);
}

void loop() {
  testar();
  delay(5000);
}
