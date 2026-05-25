#pragma once

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include "config.h"

namespace app {

enum class UiScreen : uint8_t {
  Main = 0,
  Test = 1,
  Wap = 2,
  Debug = 3,
};

constexpr uint8_t kUiScreenCount = 4;
constexpr int16_t kPrimaryButtonX = 16;
constexpr int16_t kPrimaryButtonY = 334;
constexpr int16_t kPrimaryButtonW = 190;
constexpr int16_t kPrimaryButtonH = 50;
constexpr int16_t kFooterY = 396;
constexpr int16_t kFooterH = 84;
constexpr int16_t kDurationButtonY = 280;
constexpr int16_t kDurationButtonH = 42;

inline UiScreen nextUiScreen(UiScreen screen) {
  const uint8_t next = (static_cast<uint8_t>(screen) + 1) % kUiScreenCount;
  return static_cast<UiScreen>(next);
}

inline UiScreen previousUiScreen(UiScreen screen) {
  const uint8_t value = static_cast<uint8_t>(screen);
  return static_cast<UiScreen>(value == 0 ? kUiScreenCount - 1 : value - 1);
}

inline const char *uiScreenName(UiScreen screen) {
  switch (screen) {
    case UiScreen::Main:
      return "MAIN";
    case UiScreen::Test:
      return "TEST";
    case UiScreen::Wap:
      return "WAP";
    case UiScreen::Debug:
      return "DEBUG";
  }
  return "UNKNOWN";
}

struct DisplayStatus {
  UiScreen screen;
  const char *roleName;
  const char *linkState;
  uint16_t nodeId;
  uint16_t peerNodeId;
  uint32_t txCount;
  uint32_t rxCount;
  uint32_t lastSeq;
  int16_t lastRssiDbm10;
  int16_t lastSnrDb10;
  uint32_t lastPacketAgeMs;
  bool radioEnabled;
  bool radioReady;
  int16_t radioLastError;
  bool touchReady;
  bool touched;
  uint16_t touchX;
  uint16_t touchY;
  bool powerReady;
  uint16_t batteryVoltageMv;
  uint16_t systemVoltageMv;
  uint8_t profileId;
  uint16_t profileFrequencyMhz10;
  uint16_t profileBandwidthKhz;
  uint8_t profileSpreadingFactor;
  int8_t profileTxPowerDbm;
  uint32_t missedPackets;
  uint32_t duplicatePackets;
  uint32_t lastRoundTripMs;
  uint32_t twoWayAgeMs;
  uint16_t shortPdrPercent10;
  uint16_t longPdrPercent10;
  const char *testState;
  uint8_t testProfileId;
  uint32_t testElapsedMs;
  uint32_t testRemainingMs;
  bool autoTestEnabled;
  bool hapticEnabled;
  uint16_t selectedTestSeconds;
  bool bootButtonHigh;
  bool previousButtonHigh;
  bool nextButtonHigh;
  uint16_t bootButtonPresses;
  uint16_t previousButtonPresses;
  uint16_t nextButtonPresses;
  bool radioBusyHigh;
  bool radioIrqHigh;
  bool radioCsHigh;
  bool radioRstHigh;
  bool wifiApRunning;
  uint8_t wifiClientCount;
  const char *wifiSsid;
  const char *wifiIp;
  const char *wifiPassword;
};

class DisplayView {
 public:
  bool begin() {
    pinMode(kDisplayBacklightPin, OUTPUT);
    digitalWrite(kDisplayBacklightPin, HIGH);

    if (!gfx_->begin()) {
      ready_ = false;
      return false;
    }

    ready_ = true;
    digitalWrite(kDisplayBacklightPin, HIGH);
    return true;
  }

  bool ready() const {
    return ready_;
  }

  void drawBoot(const char *message) {
    if (!ready_) {
      return;
    }

    useSans();
    gfx_->fillScreen(kBg);
    gfx_->fillRect(0, 0, kDisplayWidth, 54, BLUE);
    gfx_->setTextColor(WHITE);
    gfx_->setTextSize(2);
    gfx_->setCursor(12, 18);
    gfx_->printf("%s START", kFirmwareUiTag);

    gfx_->setTextSize(4);
    gfx_->setCursor(16, 112);
    gfx_->print("CAVE");
    gfx_->setCursor(16, 162);
    gfx_->print("LINK");

    gfx_->setTextSize(2);
    gfx_->setTextColor(LIGHTGREY);
    gfx_->setCursor(16, 252);
    gfx_->print(message);
    gfx_->setCursor(16, 414);
    gfx_->print("IO12 / IO16");
  }

  void draw(const DisplayStatus &status) {
    if (!ready_) {
      return;
    }

    useSans();
    if (status.screen != lastScreen_) {
      gfx_->fillScreen(kBg);
      lastScreen_ = status.screen;
    }

    switch (status.screen) {
      case UiScreen::Main:
        drawMain(status);
        break;
      case UiScreen::Test:
        drawTest(status);
        break;
      case UiScreen::Wap:
        drawWap(status);
        break;
      case UiScreen::Debug:
        drawDebug(status);
        break;
    }
  }

 private:
  static constexpr uint16_t kBg = BLACK;
  static constexpr uint16_t kPanel = 0x18E3;
  static constexpr uint16_t kMuted = 0x8410;
  static constexpr uint16_t kAccent = 0x04BF;

  Arduino_DataBus *bus_ = new Arduino_ESP32SPI(
      kDisplayDcPin, kDisplayCsPin, kRadioSclkPin, kRadioMosiPin, kRadioMisoPin);
  Arduino_GFX *gfx_ = new Arduino_ST7796(
      bus_, kDisplayRstPin, 0 /* rotation */, true /* IPS */, kDisplayWidth, kDisplayHeight, 49, 0);
  bool ready_ = false;
  UiScreen lastScreen_ = static_cast<UiScreen>(255);

  void useSans() {
    gfx_->setFont();
    gfx_->setTextWrap(false);
  }

  void drawMain(const DisplayStatus &status) {
    drawChrome(status, colorForState(status.linkState));
    drawHero(status.linkState, colorForState(status.linkState));

    drawMetricRow(18, 124, "RSSI", rssiWithUnitText(status));
    drawMetricRow(18, 172, "SNR", snrWithUnitText(status));
    drawMetricRow(18, 220, "Battery", batteryText(status));
    drawMetricRow(18, 268, "Profile", profileText(status));

    drawPrimaryButton(status.radioEnabled ? "STOP TX" : "START TX",
                      status.radioEnabled ? ORANGE : GREEN,
                      true);
    drawFooter(status);
  }

  void drawTest(const DisplayStatus &status) {
    const bool running = isTestActive(status.testState);
    const uint16_t stateColor = testColor(status);
    drawChrome(status, stateColor);

    gfx_->fillRect(0, 56, kDisplayWidth, kFooterY - 56, kBg);
    gfx_->setTextColor(WHITE);
    gfx_->setTextSize(2);
    gfx_->setCursor(16, 70);
    gfx_->printf("LINK TEST");

    const uint16_t progress = testProgressPercent(status);
    gfx_->setTextSize(4);
    gfx_->setCursor(16, 108);
    if (running) {
      gfx_->printf("%u%%", progress);
    } else {
      gfx_->print(status.testState);
    }
    drawProgressBar(16, 162, 190, 16, progress, stateColor);

    drawMetricPair(18, 190, "PDR", percentText(status.shortPdrPercent10), "Miss", countText(status.missedPackets));
    drawMetricPair(18, 238, "RSSI", rssiText(status), "SNR", snrText(status));

    if (!running) {
      drawDurationButtons(status);
    } else {
      drawMetricPair(18, 286, "Elapsed", secondsText(status.testElapsedMs / 1000UL),
                     "Left", secondsText(status.testRemainingMs / 1000UL));
    }

    drawPrimaryButton(running ? "STOP TEST" : "START TEST",
                      running ? ORANGE : GREEN,
                      status.radioEnabled);
    drawFooter(status);
  }

  void drawWap(const DisplayStatus &status) {
    drawChrome(status, status.wifiApRunning ? GREEN : BLUE);
    gfx_->fillRect(0, 56, kDisplayWidth, kFooterY - 56, kBg);

    gfx_->setTextColor(WHITE);
    gfx_->setTextSize(2);
    gfx_->setCursor(16, 70);
    gfx_->print("WIRELESS AP");

    gfx_->setTextColor(status.wifiApRunning ? GREEN : LIGHTGREY);
    gfx_->setTextSize(4);
    gfx_->setCursor(16, 108);
    gfx_->print(status.wifiApRunning ? "AP ON" : "AP OFF");

    drawInfoRow(18, 168, "SSID", status.wifiSsid[0] == '\0' ? "--" : status.wifiSsid);
    drawMetricPair(18, 220, "IP", status.wifiApRunning ? status.wifiIp : "--",
                   "Clients", countText(status.wifiClientCount));
    drawMetricPair(18, 268, "Pass", status.wifiPassword, "State", status.wifiApRunning ? "Ready" : "Off");

    drawPrimaryButton(status.wifiApRunning ? "STOP AP" : "START AP",
                      status.wifiApRunning ? ORANGE : GREEN,
                      true);
    drawFooter(status);
  }

  void drawDebug(const DisplayStatus &status) {
    drawChrome(status, colorForState(status.linkState));
    gfx_->fillRect(0, 56, kDisplayWidth, kFooterY - 56, kBg);

    gfx_->setTextColor(WHITE);
    gfx_->setTextSize(2);
    gfx_->setCursor(16, 70);
    gfx_->print("DEBUG");

    drawDebugCell(16, 108, "NODE", nodeText(status.nodeId));
    drawDebugCell(118, 108, "PEER", status.peerNodeId == 0 ? "--" : nodeText(status.peerNodeId));
    drawDebugCell(16, 164, "RADIO", radioText(status));
    drawDebugCell(118, 164, "ERR", signedText(status.radioLastError));
    drawDebugCell(16, 220, "TX/RX", txRxText(status));
    drawDebugCell(118, 220, "MISS", countText(status.missedPackets));
    drawDebugCell(16, 276, "RSSI", rssiText(status));
    drawDebugCell(118, 276, "SNR", snrText(status));
    drawDebugCell(16, 332, "RTT", shortMillisText(status.lastRoundTripMs));
    drawDebugCell(118, 332, "PINS", pinsText(status));

    drawPrimaryButton(status.radioReady ? (status.hapticEnabled ? "HAPTIC OFF" : "HAPTIC ON") : "START RADIO",
                      status.radioReady ? BLUE : GREEN,
                      true);
    drawFooter(status);
  }

  void drawChrome(const DisplayStatus &status, uint16_t stateColor) {
    gfx_->fillRect(0, 0, kDisplayWidth, 56, roleColor(status));
    drawCenteredText(roleNodeText(status), 18, 2, WHITE);
  }

  void drawHero(const char *text, uint16_t color) {
    gfx_->fillRect(0, 57, kDisplayWidth, 51, color);
    gfx_->setTextColor(color == YELLOW ? BLACK : WHITE);
    drawCenteredText(text, strlen(text) > 8 ? 72 : 69, strlen(text) > 8 ? 2 : 3, color == YELLOW ? BLACK : WHITE);
  }

  void drawMetricRow(int16_t x, int16_t y, const char *label, const char *value) {
    gfx_->fillRect(0, y - 4, kDisplayWidth, 46, kBg);
    gfx_->setTextColor(kMuted);
    gfx_->setTextSize(2);
    gfx_->setCursor(x, y);
    gfx_->print(label);
    gfx_->setTextColor(WHITE);
    gfx_->setTextSize(2);
    gfx_->setCursor(x, y + 22);
    gfx_->print(value);
  }

  void drawMetricPair(int16_t x, int16_t y,
                      const char *leftLabel, const char *leftValue,
                      const char *rightLabel, const char *rightValue) {
    gfx_->fillRect(0, y - 6, kDisplayWidth, 46, kBg);
    drawSmallMetric(x, y, leftLabel, leftValue);
    drawSmallMetric(118, y, rightLabel, rightValue);
  }

  void drawInfoRow(int16_t x, int16_t y, const char *label, const char *value) {
    gfx_->fillRect(0, y - 6, kDisplayWidth, 44, kBg);
    gfx_->setTextColor(kMuted);
    gfx_->setTextSize(1);
    gfx_->setCursor(x, y);
    gfx_->print(label);
    gfx_->setTextColor(WHITE);
    gfx_->setTextSize(1);
    gfx_->setCursor(x, y + 18);
    gfx_->print(value);
  }

  void drawSmallMetric(int16_t x, int16_t y, const char *label, const char *value) {
    gfx_->setTextColor(kMuted);
    gfx_->setTextSize(1);
    gfx_->setCursor(x, y);
    gfx_->print(label);
    gfx_->setTextColor(WHITE);
    gfx_->setTextSize(2);
    gfx_->setCursor(x, y + 18);
    gfx_->print(value);
  }

  void drawDebugCell(int16_t x, int16_t y, const char *label, const char *value) {
    constexpr int16_t w = 88;
    constexpr int16_t h = 48;
    gfx_->fillRect(x, y, w, h, kBg);
    gfx_->setTextColor(kMuted);
    gfx_->setTextSize(1);
    gfx_->setCursor(x, y);
    gfx_->print(label);
    gfx_->setTextColor(WHITE);
    gfx_->setTextSize(2);
    gfx_->setCursor(x, y + 20);
    gfx_->print(value);
  }

  void drawPrimaryButton(const char *label, uint16_t color, bool enabled) {
    const uint16_t fill = enabled ? color : kPanel;
    const uint16_t text = color == YELLOW ? BLACK : WHITE;
    gfx_->fillRect(kPrimaryButtonX, kPrimaryButtonY, kPrimaryButtonW, kPrimaryButtonH, fill);
    gfx_->drawRect(kPrimaryButtonX, kPrimaryButtonY, kPrimaryButtonW, kPrimaryButtonH, enabled ? WHITE : kMuted);
    gfx_->setTextColor(enabled ? text : kMuted);
    drawCenteredText(label, kPrimaryButtonY + 18, 2, enabled ? text : kMuted, kPrimaryButtonX, kPrimaryButtonW);
  }

  void drawDurationButtons(const DisplayStatus &status) {
    constexpr int16_t col = kDisplayWidth / 3;
    drawDurationButton(0, col, "10s", status.selectedTestSeconds == kQuickTestSeconds);
    drawDurationButton(col, col, "30s", status.selectedTestSeconds == kDefaultTestSeconds);
    drawDurationButton(col * 2, kDisplayWidth - (col * 2), "60s", status.selectedTestSeconds == kConfirmTestSeconds);
  }

  void drawDurationButton(int16_t x, int16_t w, const char *label, bool selected) {
    const uint16_t fill = selected ? BLUE : kPanel;
    gfx_->fillRect(x + 2, kDurationButtonY, w - 4, kDurationButtonH, fill);
    gfx_->drawRect(x + 2, kDurationButtonY, w - 4, kDurationButtonH, selected ? WHITE : kMuted);
    drawCenteredText(label, kDurationButtonY + 14, 2, WHITE, x, w);
  }

  void drawProgressBar(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t percent, uint16_t color) {
    gfx_->drawRect(x, y, w, h, kMuted);
    gfx_->fillRect(x + 2, y + 2, w - 4, h - 4, kPanel);
    const uint16_t clampedPercent = percent > 100 ? 100 : percent;
    const int16_t fillW = static_cast<int16_t>(((w - 4) * clampedPercent) / 100);
    if (fillW > 0) {
      gfx_->fillRect(x + 2, y + 2, fillW, h - 4, color);
    }
  }

  void drawFooter(const DisplayStatus &status) {
    gfx_->fillRect(0, kFooterY, kDisplayWidth, kFooterH, kPanel);
    gfx_->drawFastVLine(kDisplayWidth / 2, kFooterY, kFooterH, kMuted);
    gfx_->drawRect(0, kFooterY, kDisplayWidth, kFooterH, kMuted);
    drawCenteredText(screenIndexText(status.screen), kFooterY + 9, 1, kMuted);
    drawCenteredText("PREV", kFooterY + 42, 2, WHITE, 0, kDisplayWidth / 2);
    drawCenteredText("NEXT", kFooterY + 42, 2, WHITE, kDisplayWidth / 2, kDisplayWidth - (kDisplayWidth / 2));
  }

  void drawCenteredText(const char *text, int16_t y, uint8_t size, uint16_t color) {
    drawCenteredText(text, y, size, color, 0, kDisplayWidth);
  }

  void drawCenteredText(const char *text, int16_t y, uint8_t size, uint16_t color, int16_t x, int16_t w) {
    const int16_t textW = static_cast<int16_t>(strlen(text) * 6 * size);
    const int16_t cursorX = x + ((w - textW) / 2);
    gfx_->setTextColor(color);
    gfx_->setTextSize(size);
    gfx_->setCursor(cursorX < x ? x : cursorX, y);
    gfx_->print(text);
  }

  uint16_t roleColor(const DisplayStatus &status) const {
    return strcmp(status.roleName, "ENTRANCE") == 0 ? 0x0451 : 0xB340;
  }

  uint16_t colorForState(const char *state) const {
    if (strcmp(state, "STABLE") == 0 || strcmp(state, "TWO-WAY") == 0 || strcmp(state, "RADIO OK") == 0) {
      return GREEN;
    }
    if (strcmp(state, "WEAK") == 0 || strcmp(state, "ONE-WAY") == 0 || strcmp(state, "BEACON") == 0 ||
        strcmp(state, "NO SIGNAL") == 0) {
      return YELLOW;
    }
    if (strcmp(state, "RADIO ERR") == 0 || strcmp(state, "LOST") == 0) {
      return RED;
    }
    if (strcmp(state, "RADIO OFF") == 0 || strcmp(state, "RADIO START") == 0 ||
        strcmp(state, "PREFLIGHT") == 0 || strcmp(state, "LR1121 BEGIN") == 0) {
      return BLUE;
    }
    return ORANGE;
  }

  uint16_t testColor(const DisplayStatus &status) const {
    if (strcmp(status.testState, "PASS") == 0) {
      return GREEN;
    }
    if (strcmp(status.testState, "FAIL") == 0) {
      return RED;
    }
    if (isTestActive(status.testState)) {
      return BLUE;
    }
    return colorForState(status.linkState);
  }

  bool isTestActive(const char *state) const {
    return strcmp(state, "PENDING") == 0 ||
           strcmp(state, "MANUAL") == 0 ||
           strcmp(state, "AUTO") == 0 ||
           strcmp(state, "RECOVER") == 0;
  }

  uint16_t testProgressPercent(const DisplayStatus &status) const {
    const uint32_t totalMs = static_cast<uint32_t>(status.selectedTestSeconds) * 1000UL;
    if (totalMs == 0) {
      return 0;
    }
    if (!isTestActive(status.testState)) {
      return strcmp(status.testState, "PASS") == 0 || strcmp(status.testState, "FAIL") == 0 ? 100 : 0;
    }
    const uint32_t elapsed = status.testElapsedMs > totalMs ? totalMs : status.testElapsedMs;
    return static_cast<uint16_t>((elapsed * 100UL) / totalMs);
  }

  const char *nodeText(uint16_t node) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%04X", node);
    return buffer;
  }

  const char *roleNodeText(const DisplayStatus &status) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%s %04X", status.roleName, status.nodeId);
    return buffer;
  }

  const char *screenIndexText(UiScreen screen) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%u/%u %s",
             static_cast<unsigned>(static_cast<uint8_t>(screen) + 1),
             static_cast<unsigned>(kUiScreenCount),
             uiScreenName(screen));
    return buffer;
  }

  const char *radioText(const DisplayStatus &status) {
    if (!status.radioEnabled) {
      return "OFF";
    }
    if (status.radioReady) {
      return "OK";
    }
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "ERR %d", status.radioLastError);
    return buffer;
  }

  const char *batteryText(const DisplayStatus &status) {
    if (!status.powerReady) {
      return "--";
    }
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%.2fV", status.batteryVoltageMv / 1000.0F);
    return buffer;
  }

  const char *profileText(const DisplayStatus &status) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "P%u SF%u %ddBm", status.profileId, status.profileSpreadingFactor, status.profileTxPowerDbm);
    return buffer;
  }

  const char *percentText(uint16_t percent10) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%.0f%%", percent10 / 10.0F);
    return buffer;
  }

  const char *rssiText(const DisplayStatus &status) {
    if (status.rxCount == 0) {
      return "--";
    }
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%.0f", status.lastRssiDbm10 / 10.0F);
    return buffer;
  }

  const char *snrText(const DisplayStatus &status) {
    if (status.rxCount == 0) {
      return "--";
    }
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%.1f", status.lastSnrDb10 / 10.0F);
    return buffer;
  }

  const char *rssiWithUnitText(const DisplayStatus &status) {
    if (status.rxCount == 0) {
      return "--";
    }
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%.0f dBm", status.lastRssiDbm10 / 10.0F);
    return buffer;
  }

  const char *snrWithUnitText(const DisplayStatus &status) {
    if (status.rxCount == 0) {
      return "--";
    }
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%.1f dB", status.lastSnrDb10 / 10.0F);
    return buffer;
  }

  const char *countText(uint32_t value) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%lu", static_cast<unsigned long>(value));
    return buffer;
  }

  const char *secondsText(uint32_t value) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%lus", static_cast<unsigned long>(value));
    return buffer;
  }

  const char *millisText(uint32_t value) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%lums", static_cast<unsigned long>(value));
    return buffer;
  }

  const char *shortMillisText(uint32_t value) {
    char *buffer = nextTextBuffer();
    if (value >= 1000) {
      snprintf(buffer, kTextBufferSize, "%.1fs", value / 1000.0F);
    } else {
      snprintf(buffer, kTextBufferSize, "%lums", static_cast<unsigned long>(value));
    }
    return buffer;
  }

  const char *signedText(int16_t value) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%d", value);
    return buffer;
  }

  const char *txRxText(const DisplayStatus &status) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%lu/%lu",
             static_cast<unsigned long>(status.txCount),
             static_cast<unsigned long>(status.rxCount));
    return buffer;
  }

  const char *pinsText(const DisplayStatus &status) {
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "B%u I%u C%u R%u",
             status.radioBusyHigh ? 1 : 0,
             status.radioIrqHigh ? 1 : 0,
             status.radioCsHigh ? 1 : 0,
             status.radioRstHigh ? 1 : 0);
    return buffer;
  }

  const char *touchText(const DisplayStatus &status) {
    if (!status.touchReady) {
      return "ERR";
    }
    if (!status.touched) {
      return "OK";
    }
    char *buffer = nextTextBuffer();
    snprintf(buffer, kTextBufferSize, "%u,%u", status.touchX, status.touchY);
    return buffer;
  }

  char *nextTextBuffer() {
    textBufferIndex_ = (textBufferIndex_ + 1) % kTextBufferCount;
    return textBuffers_[textBufferIndex_];
  }

  static constexpr uint8_t kTextBufferCount = 4;
  static constexpr size_t kTextBufferSize = 32;
  char textBuffers_[kTextBufferCount][kTextBufferSize] = {};
  uint8_t textBufferIndex_ = 0;
};

}  // namespace app
