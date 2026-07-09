#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_now.h>
#include <Adafruit_ADS1X15.h>

// 0 = leitura single-ended em A0 contra GND.
// 1 = leitura diferencial A0-A1.
#define ADS_READ_DIFFERENTIAL 0

namespace {
constexpr uint8_t ESPNOW_BROADCAST[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

constexpr uint32_t SEND_INTERVAL_MS = 500;
constexpr float SHUNT_OHMS = 150.0f;

// Ajuste para a escala real do transdutor.
constexpr float PRESSURE_MIN = 0.0f;
constexpr float PRESSURE_MAX = 10.0f;
constexpr float CURRENT_MIN_MA = 4.0f;
constexpr float CURRENT_MAX_MA = 20.0f;

Adafruit_ADS1115 ads;
uint32_t sequenceNumber = 0;
uint32_t lastSendMs = 0;
bool adsAvailable = false;

struct __attribute__((packed)) PressurePacket {
  uint32_t sequence;
  uint32_t uptimeMs;
  float shuntVoltage;
  float currentMa;
  float pressure;
  bool sensorOk;
};

float mapFloat(float value, float inMin, float inMax, float outMin, float outMax) {
  return (value - inMin) * (outMax - outMin) / (inMax - inMin) + outMin;
}

void onDataSent(const uint8_t* macAddr, esp_now_send_status_t status) {
  Serial.print("ESP-NOW envio: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "ok" : "falhou");
}

bool setupEspNow() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  if (esp_now_init() != ESP_OK) {
    Serial.println("Falha ao iniciar ESP-NOW.");
    return false;
  }

  esp_now_register_send_cb(onDataSent);

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, ESPNOW_BROADCAST, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (!esp_now_is_peer_exist(ESPNOW_BROADCAST)) {
    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
      Serial.println("Falha ao adicionar peer broadcast.");
      return false;
    }
  }

  Serial.print("MAC deste transmissor: ");
  Serial.println(WiFi.macAddress());
  return true;
}

bool setupAds() {
  Wire.begin();

  if (!ads.begin(0x48)) {
    Serial.println("ADS1115 nao encontrado no endereco 0x48.");
    return false;
  }

  ads.setGain(GAIN_ONE);  // +/-4,096 V. Shunt 150 ohms em 20 mA gera 3,0 V.
  ads.setDataRate(RATE_ADS1115_128SPS);
  return true;
}

PressurePacket readPressurePacket() {
  PressurePacket packet = {};
  packet.sequence = sequenceNumber++;
  packet.uptimeMs = millis();

  if (!adsAvailable) {
    const float seconds = millis() / 1000.0f;
    const float pressure = 5.0f + 4.0f * sinf(seconds * 0.35f);
    const float currentMa = mapFloat(pressure, PRESSURE_MIN, PRESSURE_MAX, CURRENT_MIN_MA, CURRENT_MAX_MA);

    packet.shuntVoltage = currentMa * SHUNT_OHMS / 1000.0f;
    packet.currentMa = currentMa;
    packet.pressure = pressure;
    packet.sensorOk = true;
    return packet;
  }

#if ADS_READ_DIFFERENTIAL
  const int16_t raw = ads.readADC_Differential_0_1();
#else
  const int16_t raw = ads.readADC_SingleEnded(0);
#endif

  const float voltage = ads.computeVolts(raw);
  const float currentMa = (voltage / SHUNT_OHMS) * 1000.0f;
  const float pressure = mapFloat(currentMa, CURRENT_MIN_MA, CURRENT_MAX_MA, PRESSURE_MIN, PRESSURE_MAX);

  packet.shuntVoltage = voltage;
  packet.currentMa = currentMa;
  packet.pressure = pressure;
  packet.sensorOk = currentMa >= 3.5f && currentMa <= 21.5f;

  return packet;
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);

  const bool espNowOk = setupEspNow();
  adsAvailable = setupAds();

  if (!espNowOk) {
    Serial.println("Inicializacao do ESP-NOW falhou. Verifique e reinicie.");
  }

  if (!adsAvailable) {
    Serial.println("Modo teste: ADS1115 ausente, enviando pressao simulada.");
  }
}

void loop() {
  const uint32_t now = millis();
  if (now - lastSendMs < SEND_INTERVAL_MS) {
    return;
  }
  lastSendMs = now;

  PressurePacket packet = readPressurePacket();
  const esp_err_t result = esp_now_send(
      ESPNOW_BROADCAST,
      reinterpret_cast<const uint8_t*>(&packet),
      sizeof(packet));

  Serial.printf(
      "seq=%lu | V=%.4f | I=%.3f mA | P=%.2f bar | sensor=%s | send=%s\n",
      static_cast<unsigned long>(packet.sequence),
      packet.shuntVoltage,
      packet.currentMa,
      packet.pressure,
      adsAvailable ? (packet.sensorOk ? "ok" : "fora_da_faixa") : "simulado",
      result == ESP_OK ? "ok" : "erro");
}
