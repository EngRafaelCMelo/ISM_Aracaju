#include <Arduino.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <esp_now.h>

TFT_eSPI tft;

namespace {
constexpr float PRESSURE_MIN = 0.0f;
constexpr float PRESSURE_MAX = 100.0f;
constexpr float ALARM_LOW = 10.0f;
constexpr float ALARM_HIGH = 90.0f;
constexpr uint32_t SIGNAL_TIMEOUT_MS = 5000;

constexpr uint16_t BACKGROUND = 0x0841;
constexpr uint16_t PANEL = 0x10A2;
constexpr uint16_t BORDER = 0x39E7;
constexpr uint16_t HEADER = 0x0014;

volatile float receivedPressure = 0.0f;
volatile float receivedCurrentMa = 0.0f;
volatile bool receivedSensorOk = false;
volatile uint32_t lastPacketTime = 0;
volatile bool newPressureAvailable = false;

struct __attribute__((packed)) PressurePacket {
  float pressureBar;
  float currentMa;
  bool sensorOk;
};

uint16_t statusColor(float pressure) {
  if (pressure <= ALARM_LOW || pressure >= ALARM_HIGH) return TFT_RED;
  if (pressure <= 20.0f || pressure >= 80.0f) return TFT_YELLOW;
  return TFT_GREEN;
}

const char* statusText(float pressure) {
  if (pressure <= ALARM_LOW) return "PRESSAO BAIXA";
  if (pressure >= ALARM_HIGH) return "PRESSAO ALTA";
  if (pressure <= 20.0f || pressure >= 80.0f) return "ATENCAO";
  return "NORMAL";
}

void drawStaticScreen() {
  tft.fillScreen(BACKGROUND);

  tft.fillRect(0, 0, 480, 48, HEADER);
  tft.drawFastHLine(0, 47, 480, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, HEADER);
  tft.setTextSize(1);
  tft.drawString("ISM Engeenigering Systems", 240, 23, 2);
  tft.setTextSize(1);

  tft.fillRoundRect(12, 60, 310, 210, 8, PANEL);
  tft.drawRoundRect(12, 60, 310, 210, 8, BORDER);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("PRESSAO MEDIDA", 28, 74, 2);
  tft.setTextDatum(TR_DATUM);
  tft.drawString("PT-101", 304, 74, 2);

  tft.drawRoundRect(32, 181, 270, 28, 5, TFT_LIGHTGREY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, PANEL);
  for (int value = 0; value <= 100; value += 20) {
    const int x = 34 + value * 266 / 100;
    tft.drawFastVLine(x, 211, 8, TFT_LIGHTGREY);
    tft.drawString(String(value), x, 232, 2);
  }
  tft.drawString("Faixa: 0 a 100 bar", 167, 255, 2);

  tft.fillRoundRect(334, 60, 134, 210, 8, PANEL);
  tft.drawRoundRect(334, 60, 134, 210, 8, BORDER);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_CYAN, PANEL);
  tft.drawString("PROCESSO", 401, 78, 2);
  tft.drawFastHLine(350, 94, 102, BORDER);

  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("Limite alto", 401, 112, 2);
  tft.setTextColor(TFT_RED, PANEL);
  tft.drawString("90 bar", 401, 132, 2);

  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("Limite baixo", 401, 158, 2);
  tft.setTextColor(TFT_YELLOW, PANEL);
  tft.drawString("10 bar", 401, 178, 2);

  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("Valor exato", 401, 206, 2);

  tft.fillRect(0, 282, 480, 38, HEADER);
  tft.drawFastHLine(0, 282, 480, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, HEADER);
  tft.drawString("Projeto de Rafael C. Melo", 240, 302, 2);
}

void updateScreen(float pressure, bool sensorOk) {
  pressure = constrain(pressure, PRESSURE_MIN, PRESSURE_MAX);
  const uint16_t color = sensorOk ? statusColor(pressure) : TFT_ORANGE;

  tft.fillRect(28, 98, 276, 68, PANEL);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(color, PANEL);
  // Exibe sempre a leitura recebida, inclusive quando o transmissor sinaliza
  // sensor desconectado. O estado de falha continua indicado no painel lateral.
  tft.drawString(String(pressure, 1), 226, 132, 7);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_WHITE, PANEL);
  tft.drawString("bar", 238, 142, 4);

  const int barWidth =
      constrain(static_cast<int>(pressure * 266.0f / PRESSURE_MAX), 0, 266);
  tft.fillRoundRect(34, 183, 266, 24, 4, TFT_BLACK);
  if (sensorOk && barWidth > 0)
    tft.fillRoundRect(34, 183, barWidth, 24, 4, color);

  tft.fillRect(346, 222, 110, 38, PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(color, PANEL);
  tft.drawString(sensorOk ? statusText(pressure) : "FALHA SENSOR", 401, 247, 2);

  tft.fillRect(346, 216, 110, 24, PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_CYAN, PANEL);
  tft.drawString(String(pressure, 2) + " bar", 401, 226, 2);
}

void showNoSignal() {
  tft.fillRect(28, 98, 276, 68, PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_RED, PANEL);
  tft.drawString("--", 167, 132, 7);
  tft.fillRoundRect(34, 183, 266, 24, 4, TFT_BLACK);
  tft.fillRect(346, 218, 110, 42, PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_RED, PANEL);
  tft.drawString("SEM SINAL", 401, 242, 2);
}

void storePressure(const uint8_t* data, int dataLength) {
  if (dataLength != sizeof(PressurePacket)) return;

  PressurePacket packet;
  memcpy(&packet, data, sizeof(packet));
  if (!isfinite(packet.pressureBar) || !isfinite(packet.currentMa) ||
      packet.pressureBar < PRESSURE_MIN ||
      packet.pressureBar > PRESSURE_MAX) return;

  receivedPressure = packet.pressureBar;
  receivedCurrentMa = packet.currentMa;
  receivedSensorOk = packet.sensorOk;
  lastPacketTime = millis();
  newPressureAvailable = true;
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onPressureReceived(const esp_now_recv_info_t* info, const uint8_t* data,
                        int dataLength) {
  storePressure(data, dataLength);
}
#else
void onPressureReceived(const uint8_t* senderMac, const uint8_t* data,
                        int dataLength) {
  storePressure(data, dataLength);
}
#endif
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);

  tft.init();
  tft.setRotation(3);
  drawStaticScreen();
  showNoSignal();

  Serial.println("Supervisorio ISM Engeenigering Systems iniciado.");
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  Serial.print("MAC do receptor ESP-NOW: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ERRO ao iniciar ESP-NOW.");
    return;
  }

  esp_now_register_recv_cb(onPressureReceived);
  Serial.println("ESP-NOW pronto. Aguardando pressao em bar...");
}

void loop() {
  static bool signalLost = true;

  if (newPressureAvailable) {
    const float pressure = receivedPressure;
    const float currentMa = receivedCurrentMa;
    const bool sensorOk = receivedSensorOk;
    newPressureAvailable = false;
    updateScreen(pressure, sensorOk);
    signalLost = false;
    Serial.printf("Recebido: %.2f mA | %.1f bar | %s\n", currentMa,
                  pressure,
                  sensorOk ? statusText(pressure) : "FALHA NO TRANSDUTOR");
  }

  if (!signalLost && millis() - lastPacketTime > SIGNAL_TIMEOUT_MS) {
    showNoSignal();
    signalLost = true;
    Serial.println("ESP-NOW: sinal perdido.");
  }

  delay(10);
}
