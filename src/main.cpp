#include <Arduino.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <esp_now.h>

#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif

#ifndef ESP_ARDUINO_VERSION_MAJOR
#define ESP_ARDUINO_VERSION_MAJOR 2
#endif

TFT_eSPI tft;

namespace {
constexpr float PRESSURE_MIN = 0.0f;
constexpr float PRESSURE_MAX = 10.0f;
constexpr float ALARM_LOW = 1.0f;
constexpr float ALARM_HIGH = 9.0f;

constexpr uint16_t BACKGROUND = 0x0841;
constexpr uint16_t PANEL = 0x10A2;
constexpr uint16_t BORDER = 0x39E7;
constexpr uint16_t HEADER = 0x0014;
constexpr uint32_t LINK_TIMEOUT_MS = 3000;

struct __attribute__((packed)) PressurePacket {
  uint32_t sequence;
  uint32_t uptimeMs;
  float shuntVoltage;
  float currentMa;
  float pressure;
  bool sensorOk;
};

volatile bool hasNewPacket = false;
PressurePacket latestPacket = {};
uint8_t latestSenderMac[6] = {};
volatile uint32_t lastReceiveMs = 0;
float previousPressure = 0.0f;
portMUX_TYPE packetMux = portMUX_INITIALIZER_UNLOCKED;

uint16_t statusColor(float pressure, bool linkOk, bool sensorOk) {
  if (!linkOk) {
    return TFT_DARKGREY;
  }
  if (!sensorOk) {
    return TFT_ORANGE;
  }
  if (pressure <= ALARM_LOW || pressure >= ALARM_HIGH) {
    return TFT_RED;
  }
  if (pressure <= 2.0f || pressure >= 8.0f) {
    return TFT_YELLOW;
  }
  return TFT_GREEN;
}

const char* statusText(float pressure, bool linkOk, bool sensorOk) {
  if (!linkOk) return "SEM SINAL";
  if (!sensorOk) return "SENSOR ERRO";
  if (pressure <= ALARM_LOW) return "PRESSAO BAIXA";
  if (pressure >= ALARM_HIGH) return "PRESSAO ALTA";
  if (pressure <= 2.0f || pressure >= 8.0f) return "ATENCAO";
  return "NORMAL";
}

void drawStaticScreen() {
  tft.fillScreen(BACKGROUND);

  // Cabecalho.
  tft.fillRect(0, 0, 480, 48, HEADER);
  tft.drawFastHLine(0, 47, 480, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, HEADER);
  tft.setTextSize(2);
  tft.drawString("ISM Engenharia", 240, 23, 2);
  tft.setTextSize(1);

  // Painel principal.
  tft.fillRoundRect(12, 60, 310, 210, 8, PANEL);
  tft.drawRoundRect(12, 60, 310, 210, 8, BORDER);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("PRESSAO MEDIDA", 28, 74, 2);
  tft.setTextDatum(TR_DATUM);
  tft.drawString("PT-101", 304, 74, 2);

  // Barra e escala de 0 a 10 bar.
  tft.drawRoundRect(32, 181, 270, 28, 5, TFT_LIGHTGREY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, PANEL);
  for (int value = 0; value <= 10; value += 2) {
    const int x = 34 + value * 266 / 10;
    tft.drawFastVLine(x, 211, 8, TFT_LIGHTGREY);
    tft.drawString(String(value), x, 232, 2);
  }
  tft.drawString("Faixa: 0 a 10 bar", 167, 255, 2);

  // Painel de informacoes.
  tft.fillRoundRect(334, 60, 134, 210, 8, PANEL);
  tft.drawRoundRect(334, 60, 134, 210, 8, BORDER);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_CYAN, PANEL);
  tft.drawString("PROCESSO", 401, 78, 2);
  tft.drawFastHLine(350, 94, 102, BORDER);

  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("Limite alto", 401, 112, 2);
  tft.setTextColor(TFT_RED, PANEL);
  tft.drawString("9.0 bar", 401, 132, 2);

  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("Limite baixo", 401, 158, 2);
  tft.setTextColor(TFT_YELLOW, PANEL);
  tft.drawString("1.0 bar", 401, 178, 2);

  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("Tendencia", 401, 206, 2);

  // Rodape.
  tft.fillRect(0, 282, 480, 38, HEADER);
  tft.drawFastHLine(0, 282, 480, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, HEADER);
  tft.drawString("Projeto de Rafael C. Melo", 240, 302, 2);
}

void updateScreen(float pressure, bool linkOk, bool sensorOk) {
  const uint16_t color = statusColor(pressure, linkOk, sensorOk);
  const float displayPressure = constrain(pressure, PRESSURE_MIN, PRESSURE_MAX);

  // Valor principal.
  tft.fillRect(28, 98, 276, 68, PANEL);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(color, PANEL);
  tft.drawString(String(displayPressure, 2), 226, 132, 7);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_WHITE, PANEL);
  tft.drawString("bar", 238, 142, 4);

  // Preenchimento proporcional da barra.
  const int barWidth =
      constrain(static_cast<int>(displayPressure * 266.0f / 10.0f), 0, 266);
  tft.fillRoundRect(34, 183, 266, 24, 4, TFT_BLACK);
  if (barWidth > 0) {
    tft.fillRoundRect(34, 183, barWidth, 24, 4, color);
  }

  // Estado e tendencia.
  tft.fillRect(346, 222, 110, 38, PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(color, PANEL);
  tft.drawString(statusText(displayPressure, linkOk, sensorOk), 401, 247, 2);

  tft.fillRect(374, 218, 54, 20, PANEL);
  tft.setTextColor(TFT_CYAN, PANEL);
  const char* trend = "----";
  if (linkOk && sensorOk) {
    trend = displayPressure > previousPressure + 0.02f ? "SUBINDO" :
            displayPressure < previousPressure - 0.02f ? "CAINDO" : "ESTAVEL";
  }
  tft.drawString(trend, 401, 226, 1);

  if (linkOk && sensorOk) {
    previousPressure = displayPressure;
  }
}

void printMac(const uint8_t* mac) {
  for (int i = 0; i < 6; i++) {
    if (i > 0) Serial.print(":");
    if (mac[i] < 16) Serial.print("0");
    Serial.print(mac[i], HEX);
  }
}

void storeIncomingPacket(const uint8_t* senderMac, const uint8_t* incomingData, int len) {
  if (len != sizeof(PressurePacket)) {
    return;
  }

  portENTER_CRITICAL(&packetMux);
  memcpy(&latestPacket, incomingData, sizeof(latestPacket));
  memcpy(latestSenderMac, senderMac, 6);
  lastReceiveMs = millis();
  hasNewPacket = true;
  portEXIT_CRITICAL(&packetMux);
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onDataReceived(const esp_now_recv_info_t* info, const uint8_t* incomingData, int len) {
  storeIncomingPacket(info->src_addr, incomingData, len);
}
#else
void onDataReceived(const uint8_t* macAddr, const uint8_t* incomingData, int len) {
  storeIncomingPacket(macAddr, incomingData, len);
}
#endif

bool setupEspNow() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  if (esp_now_init() != ESP_OK) {
    Serial.println("Falha ao iniciar ESP-NOW.");
    return false;
  }

  esp_now_register_recv_cb(onDataReceived);

  Serial.print("MAC deste receptor: ");
  Serial.println(WiFi.macAddress());
  return true;
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);

  tft.init();
  tft.setRotation(3);  // Rotacao de 180 graus em relacao a paisagem normal.
  drawStaticScreen();
  updateScreen(0.0f, false, false);

  setupEspNow();

  Serial.println("Supervisorio ISM Engenharia iniciado.");
}

void loop() {
  static uint32_t lastScreenRefresh = 0;
  static bool previousLinkOk = false;

  const bool linkOk = millis() - lastReceiveMs < LINK_TIMEOUT_MS;

  if (hasNewPacket) {
    portENTER_CRITICAL(&packetMux);
    PressurePacket packetCopy = latestPacket;
    uint8_t senderCopy[6];
    memcpy(senderCopy, latestSenderMac, 6);
    hasNewPacket = false;
    portEXIT_CRITICAL(&packetMux);

    updateScreen(packetCopy.pressure, linkOk, packetCopy.sensorOk);
    lastScreenRefresh = millis();
    previousLinkOk = linkOk;

    Serial.print("Recebido de ");
    printMac(senderCopy);
    Serial.printf(
        " | seq=%lu | V=%.4f | I=%.3f mA | P=%.2f bar | %s\n",
        static_cast<unsigned long>(packetCopy.sequence),
        packetCopy.shuntVoltage,
        packetCopy.currentMa,
        packetCopy.pressure,
        statusText(packetCopy.pressure, linkOk, packetCopy.sensorOk));
  }

  if (linkOk != previousLinkOk || millis() - lastScreenRefresh > 1000) {
    portENTER_CRITICAL(&packetMux);
    PressurePacket packetCopy = latestPacket;
    portEXIT_CRITICAL(&packetMux);

    updateScreen(packetCopy.pressure, linkOk, packetCopy.sensorOk);
    lastScreenRefresh = millis();
    previousLinkOk = linkOk;
  }

  delay(20);
}
