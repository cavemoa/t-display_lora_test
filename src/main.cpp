#include <Arduino.h>
#include "app_state.h"
#include "config.h"
#include "display_view.h"
#include "haptic_service.h"
#include "input_service.h"
#include "packets.h"
#include "power_service.h"
#include "radio_service.h"
#include "settings_service.h"
#include "web_service.h"

namespace {

app::DisplayView display;
app::HapticService haptic;
app::InputService input;
app::PowerService power;
app::RadioService radio;
app::SettingsService settings;
app::WebService web;
app::AppState appState;

uint32_t nextBeaconMs = 0;
uint32_t nextDisplayMs = 0;
uint32_t nextSerialStatusMs = 0;
uint32_t nextTouchLogMs = 0;
uint32_t nextLostBuzzMs = 0;
uint32_t lastTouchActionMs = 0;
uint16_t selectedTestSeconds = app::kDefaultTestSeconds;
app::UiScreen currentScreen = app::UiScreen::Main;
bool radioStartAttempted = false;
bool radioInitInProgress = false;
bool radioUserEnabled = app::kRadioAutoStart;
char serialCommandBuffer[96] = {};
uint8_t serialCommandLength = 0;
uint8_t pendingResultProfileId = 0;
uint16_t pendingResultWindowSeconds = 0;
uint16_t pendingResultValue = 0;
uint8_t pendingResultSendsRemaining = 0;
uint32_t nextResultSendMs = 0;
uint32_t resultExchangeEndsMs = 0;
uint8_t walkingProfileId = app::kDefaultProfileId;

struct RangeTestState {
  bool active = false;
  bool done = false;
  bool pendingNext = false;
  uint8_t index = 0;
  uint8_t currentProfileId = 0;
  uint8_t bestProfileId = 0;
  uint16_t windowSeconds = app::kDefaultTestSeconds;
  uint32_t nextStepDueMs = 0;
};

RangeTestState rangeTest;

struct TestResultEntry {
  uint32_t id = 0;
  uint32_t endedMs = 0;
  uint8_t profileId = app::kDefaultProfileId;
  uint16_t windowSeconds = app::kDefaultTestSeconds;
  bool localKnown = false;
  bool localPassed = false;
  bool peerKnown = false;
  bool peerPassed = false;
  uint16_t pdrPercent10 = 0;
  int16_t rssiDbm10 = 0;
  int16_t snrDb10 = 0;
  uint32_t missedPackets = 0;
  uint32_t rxCount = 0;
  uint32_t txCount = 0;
  uint32_t rttMs = 0;
};

constexpr uint8_t kResultHistoryCount = 12;
constexpr uint32_t kPeerResultMergeMs = 120000;
TestResultEntry resultHistory[kResultHistoryCount];
uint8_t resultHistoryWriteIndex = 0;
uint8_t resultHistoryStored = 0;
uint32_t nextResultHistoryId = 0;
uint8_t pendingPeerResultProfileId = 0;
uint16_t pendingPeerResultWindowSeconds = 0;
bool pendingPeerResultPassed = false;
uint32_t pendingPeerResultMs = 0;

#if APP_RADIO_SMOKE_TEST
const char *radioSmokeLinkState = "RADIO OFF";
bool radioSmokeDone = false;
bool radioSmokeOk = false;
#endif

void drawDisplay();
bool ensureRadioEnabledForAction();
bool beginProfileTest(uint8_t profileId, uint16_t seconds, bool adaptive);
void stopActiveTest();
void toggleRadioFromUi();
void setScreen(app::UiScreen screen);
void selectProfile(uint8_t profileId);
void confirmSelectedProfile();
void clearPendingProfileResult();
bool startRangeTest(uint16_t seconds);
void cancelRangeTest();
void continueRangeTestIfReady();
void toggleWebApFromUi();
String buildWebStatusJson();
String buildWebTestJson();
String buildWebResultsJson();
String handleWebAction(const char *action, int value);
const char *webApSsid();
void printWebStatus();
void recordLocalTestResult(bool passed);
void notePeerTestResult(uint8_t profileId, uint16_t windowSeconds, bool passed);

void waitForSerial() {
  const uint32_t startMs = millis();
  while (!Serial && millis() - startMs < 3000) {
    delay(10);
  }
}

const char *linkStateName() {
  if (!radioUserEnabled) {
    return "RADIO OFF";
  }
  if (radioInitInProgress) {
    return "RADIO START";
  }
  if (!radioStartAttempted && !radio.metrics().ready) {
    return "RADIO OFF";
  }
  if (radio.metrics().ready && !app::kRadioRxEnabled) {
    return "RADIO OK";
  }
  return appState.linkStateName(radio.metrics(), settings.role());
}

const char *displayStateName() {
  switch (appState.testState) {
    case app::TestState::PendingProfileChange:
      return "TEST SET";
    case app::TestState::RunningManual:
    case app::TestState::RunningAdaptive:
      return "TEST RUN";
    case app::TestState::Recovering:
      return "RECOVER";
    case app::TestState::Passed:
      return "PASS";
    case app::TestState::Failed:
      return "FAIL";
    case app::TestState::Idle:
      break;
  }
  return linkStateName();
}

void startRadioForeground() {
  if (radio.metrics().ready || radioInitInProgress) {
    radioUserEnabled = true;
    return;
  }

  bool ok = false;
  radioUserEnabled = true;
  radioStartAttempted = true;
  radioInitInProgress = true;
  Serial.println("[radio] foreground init requested");
  drawDisplay();

  if (radio.preflight(app::kRadioBusyStartupTimeoutMs)) {
    ok = radio.begin(settings.profile());
  }

  radioInitInProgress = false;
  if (ok) {
    Serial.println("[radio] foreground init ok");
    haptic.buzz(100, 100);
  } else {
    Serial.printf("[radio] foreground init failed err=%d\n", radio.metrics().lastError);
    haptic.buzz(220, 280);
  }
  drawDisplay();
}

bool ensureRadioEnabledForAction() {
  radioUserEnabled = true;
  if (!radio.metrics().ready) {
    if (!app::kRadioUiStartAllowed) {
      Serial.println("[radio] UI radio start disabled");
      return false;
    }
    startRadioForeground();
  }
  return radio.metrics().ready;
}

bool isValidTestWindowSeconds(uint16_t seconds) {
  return seconds == app::kQuickTestSeconds ||
         seconds == app::kDefaultTestSeconds ||
         seconds == app::kConfirmTestSeconds;
}

bool testControlBusy() {
  return appState.testRunning() ||
         pendingResultProfileId != 0 ||
         appState.pendingProfileId != 0 ||
         rangeTest.active ||
         rangeTest.pendingNext;
}

void toggleRadioFromUi() {
  if (radioUserEnabled) {
    radioUserEnabled = false;
    Serial.println("[ui] radio activity=off");
    cancelRangeTest();
    clearPendingProfileResult();
    if (appState.testRunning()) {
      appState.startRecovery(walkingProfileId);
    }
  } else {
    Serial.println("[ui] radio activity=on");
    ensureRadioEnabledForAction();
  }
  drawDisplay();
}

void printWebStatus() {
  Serial.printf("wifi,ap=%s,ssid=%s,ip=%s,clients=%u,password=%s\n",
                web.running() ? "on" : "off",
                web.running() ? web.ssid() : webApSsid(),
                web.ipText(),
                web.clientCount(),
                app::kWifiApPassword);
}

void toggleWebApFromUi() {
  if (web.running()) {
    web.stop();
    Serial.println("[wifi] ap off");
    if (settings.hapticEnabled()) {
      haptic.buzz(120, 90);
    }
  } else {
    const bool ok = web.begin(webApSsid(),
                              app::kWifiApPassword,
                              buildWebStatusJson,
                              buildWebTestJson,
                              buildWebResultsJson,
                              handleWebAction);
    Serial.printf("[wifi] ap %s ssid=%s ip=%s\n", ok ? "on" : "failed", web.ssid(), web.ipText());
    if (settings.hapticEnabled()) {
      haptic.buzz(ok ? 120 : 240, ok ? 90 : 260);
    }
  }
  printWebStatus();
  drawDisplay();
}

void printBootInfo(bool displayReady, bool radioReady, bool powerReady, bool settingsReady) {
  const app::RadioProfile &profile = settings.profile();
  Serial.println();
  Serial.println("T-Display S3 Pro LR1121 cave LoRa test");
  Serial.printf("firmware_ui=%s screens=%u buttons=IO12-prev,IO16-next\n",
                app::kFirmwareUiTag,
                static_cast<unsigned>(app::kUiScreenCount));
  Serial.printf("role=%s node=%04X settings=%s role_override=%s\n",
                settings.roleName(),
                app::localNodeId(),
                settingsReady ? "ok" : "defaults",
                settings.roleOverrideEnabled() ? "on" : "off");
  Serial.printf("chip=%s cpu=%uMHz flash=%lu psram=%s\n",
                ESP.getChipModel(),
                ESP.getCpuFreqMHz(),
                static_cast<unsigned long>(ESP.getFlashChipSize()),
                psramFound() ? "yes" : "no");
  Serial.printf("display=%s radio=%s touch=%s power=%s\n",
                displayReady ? "ok" : "failed",
                radioReady ? "ok" : "failed",
                input.touchReady() ? "ok" : "failed",
                powerReady ? "ok" : "failed");
  if (powerReady) {
    const app::PowerStatus &status = power.status();
    Serial.printf("power=id=0x%02X input=%umV battery=%umV system=%umV charge=%s current=%umA\n",
                  status.deviceId,
                  status.inputVoltageMv,
                  status.batteryVoltageMv,
                  status.systemVoltageMv,
                  power.chargeStatusName(),
                  status.chargeCurrentMa);
  }
  Serial.printf("settings=region=%s,profile_id=%u,auto_test=%s,haptic=%s\n",
                settings.regionName(),
                settings.profileId(),
                settings.autoTestEnabled() ? "on" : "off",
                settings.hapticEnabled() ? "on" : "off");
  Serial.printf("radio_config=auto_start=%s,rx=%s,ui_start=%s\n",
                app::kRadioAutoStart ? "on" : "off",
                app::kRadioRxEnabled ? "on" : "off",
                app::kRadioUiStartAllowed ? "on" : "off");
  Serial.printf("profile=%s,%.1fMHz,bw=%.1fkHz,sf=%u,cr=%u,tx_power=%ddBm,crc=%s\n",
                profile.name,
                app::profileFrequencyMhz(profile),
                profile.bandwidthKhz,
                profile.spreadingFactor,
                profile.codingRate,
                profile.txPowerDbm,
                profile.crcEnabled ? "on" : "off");
  Serial.println("csv,time_ms,role,node,peer,state,tx,rx,seq,missed,dupes,short_pdr,long_pdr,rtt_ms,two_way_age_ms,profile,test_state,test_remaining_ms,rssi_dbm,snr_db,battery_mv,touch_x,touch_y");
}

void printCsvStatus() {
  const app::RadioMetrics &metrics = radio.metrics();
  const app::TouchPoint &touch = input.touch();
  const app::PowerStatus &powerStatus = power.status();
  Serial.printf("csv,%lu,%s,%04X,%04X,%s,%lu,%lu,%lu,%lu,%lu,%.1f,%.1f,%lu,%lu,%u,%s,%lu,%.1f,%.1f,%u,%u,%u\n",
                static_cast<unsigned long>(millis()),
                settings.roleName(),
                app::localNodeId(),
                appState.peerNodeId,
                linkStateName(),
                static_cast<unsigned long>(metrics.txCount),
                static_cast<unsigned long>(metrics.rxCount),
                static_cast<unsigned long>(metrics.lastSeq),
                static_cast<unsigned long>(appState.missedPackets),
                static_cast<unsigned long>(appState.duplicatePackets),
                appState.shortWindow.pdrPercent10() / 10.0F,
                appState.longWindow.pdrPercent10() / 10.0F,
                static_cast<unsigned long>(appState.lastRoundTripMs),
                static_cast<unsigned long>(appState.twoWayAgeMs()),
                settings.profileId(),
                appState.testStateName(),
                static_cast<unsigned long>(appState.testRemainingMs()),
                metrics.lastRssiDbm10 / 10.0F,
                metrics.lastSnrDb10 / 10.0F,
                powerStatus.batteryVoltageMv,
                touch.touched ? touch.x : 0,
                touch.touched ? touch.y : 0);
}

uint16_t parseTestSeconds(const String &command) {
  if (command.indexOf("10") >= 0) {
    return app::kQuickTestSeconds;
  }
  if (command.indexOf("60") >= 0) {
    return app::kConfirmTestSeconds;
  }
  return app::kDefaultTestSeconds;
}

const char *webApSsid() {
  static char ssid[33] = {};
  snprintf(ssid, sizeof(ssid), "CaveLink-%s-%04X", settings.roleName(), app::localNodeId());
  return ssid;
}

String jsonEscape(const char *value) {
  String escaped;
  escaped.reserve(strlen(value) + 8);
  for (const char *cursor = value; *cursor != '\0'; ++cursor) {
    switch (*cursor) {
      case '\\':
        escaped += "\\\\";
        break;
      case '"':
        escaped += "\\\"";
        break;
      case '\n':
        escaped += "\\n";
        break;
      case '\r':
        break;
      default:
        escaped += *cursor;
        break;
    }
  }
  return escaped;
}

void appendJsonString(String &json, const char *key, const char *value) {
  json += '"';
  json += key;
  json += "\":\"";
  json += jsonEscape(value);
  json += '"';
}

void appendJsonNumber(String &json, const char *key, long value) {
  json += '"';
  json += key;
  json += "\":";
  json += value;
}

void appendJsonFloat(String &json, const char *key, float value, uint8_t decimals = 1) {
  char buffer[24] = {};
  dtostrf(value, 0, decimals, buffer);
  json += '"';
  json += key;
  json += "\":";
  json += buffer;
}

void appendJsonBool(String &json, const char *key, bool value) {
  json += '"';
  json += key;
  json += "\":";
  json += value ? "true" : "false";
}

void appendProfileJson(String &json, const app::RadioProfile &profile) {
  json += '{';
  appendJsonNumber(json, "id", profile.profileId);
  json += ',';
  appendJsonString(json, "name", profile.name);
  json += ',';
  appendJsonFloat(json, "bandwidth", profile.bandwidthKhz);
  json += ',';
  appendJsonNumber(json, "sf", profile.spreadingFactor);
  json += ',';
  appendJsonNumber(json, "tx_power", profile.txPowerDbm);
  json += ',';
  appendJsonNumber(json, "airtime_ms", app::profileAirtimeMs(profile));
  json += ',';
  appendJsonNumber(json, "interval_ms", app::profilePacketIntervalMs(profile));
  json += '}';
}

bool mergePeerResultIntoHistory(uint8_t profileId, uint16_t windowSeconds, bool passed) {
  const uint32_t now = millis();
  for (uint8_t i = 0; i < resultHistoryStored; ++i) {
    const uint8_t index = (resultHistoryWriteIndex + kResultHistoryCount - 1 - i) % kResultHistoryCount;
    TestResultEntry &entry = resultHistory[index];
    if (entry.profileId == profileId &&
        entry.windowSeconds == windowSeconds &&
        entry.localKnown &&
        now - entry.endedMs <= kPeerResultMergeMs) {
      entry.peerKnown = true;
      entry.peerPassed = passed;
      return true;
    }
  }
  return false;
}

void notePeerTestResult(uint8_t profileId, uint16_t windowSeconds, bool passed) {
  if (mergePeerResultIntoHistory(profileId, windowSeconds, passed)) {
    return;
  }

  pendingPeerResultProfileId = profileId;
  pendingPeerResultWindowSeconds = windowSeconds;
  pendingPeerResultPassed = passed;
  pendingPeerResultMs = millis();
}

void recordLocalTestResult(bool passed) {
  const app::RadioMetrics &metrics = radio.metrics();
  TestResultEntry &entry = resultHistory[resultHistoryWriteIndex];
  entry = {};
  entry.id = ++nextResultHistoryId;
  entry.endedMs = millis();
  entry.profileId = appState.testProfileId;
  entry.windowSeconds = appState.testWindowSeconds;
  entry.localKnown = true;
  entry.localPassed = passed;
  entry.pdrPercent10 = appState.currentTestPdrPercent10();
  entry.rssiDbm10 = metrics.lastRssiDbm10;
  entry.snrDb10 = metrics.lastSnrDb10;
  entry.missedPackets = appState.currentTestMissedPackets();
  entry.rxCount = appState.currentTestReceivedPackets();
  entry.txCount = metrics.txCount;
  entry.rttMs = appState.lastRoundTripMs;

  if (pendingPeerResultProfileId == entry.profileId &&
      pendingPeerResultWindowSeconds == entry.windowSeconds &&
      entry.endedMs - pendingPeerResultMs <= kPeerResultMergeMs) {
    entry.peerKnown = true;
    entry.peerPassed = pendingPeerResultPassed;
    pendingPeerResultProfileId = 0;
    pendingPeerResultWindowSeconds = 0;
    pendingPeerResultMs = 0;
  }

  resultHistoryWriteIndex = (resultHistoryWriteIndex + 1) % kResultHistoryCount;
  if (resultHistoryStored < kResultHistoryCount) {
    ++resultHistoryStored;
  }
}

String buildWebStatusJson() {
  const app::RadioMetrics &metrics = radio.metrics();
  const app::PowerStatus &powerStatus = power.status();
  const app::RadioProfile &profile = settings.profile();
  const bool showTestMetrics = appState.testRunning() || appState.testResultVisible();
  const uint16_t pdrPercent10 = showTestMetrics ? appState.currentTestPdrPercent10() : appState.shortWindow.pdrPercent10();
  const uint32_t missedPackets = showTestMetrics ? appState.currentTestMissedPackets() : appState.missedPackets;
  const uint32_t totalMs = static_cast<uint32_t>(selectedTestSeconds) * 1000UL;
  uint16_t progress = 0;
  if (totalMs > 0) {
    const bool running = appState.testState == app::TestState::PendingProfileChange ||
                         appState.testState == app::TestState::RunningManual ||
                         appState.testState == app::TestState::RunningAdaptive ||
                         appState.testState == app::TestState::Recovering;
    if (running) {
      const uint32_t elapsed = appState.testElapsedMs() > totalMs ? totalMs : appState.testElapsedMs();
      progress = static_cast<uint16_t>((elapsed * 100UL) / totalMs);
    } else if (appState.testResultVisible()) {
      progress = 100;
    }
  }

  char nodeText[8] = {};
  char peerText[8] = {};
  snprintf(nodeText, sizeof(nodeText), "%04X", app::localNodeId());
  snprintf(peerText, sizeof(peerText), "%04X", appState.peerNodeId);

  String json;
  json.reserve(2600);
  json += '{';
  appendJsonString(json, "role", settings.roleName());
  json += ',';
  appendJsonString(json, "node", nodeText);
  json += ',';
  appendJsonString(json, "peer", appState.peerNodeId == 0 ? "--" : peerText);
  json += ',';
  appendJsonString(json, "link", linkStateName());
  json += ',';
  appendJsonString(json, "display", displayStateName());
  json += ',';
  appendJsonString(json, "test", appState.testStateName());
  json += ',';
  appendJsonNumber(json, "profile_id", profile.profileId);
  json += ',';
  appendJsonString(json, "profile_name", profile.name);
  json += ',';
  appendJsonNumber(json, "walking_profile_id", walkingProfileId);
  json += ',';
  appendJsonFloat(json, "bandwidth", profile.bandwidthKhz);
  json += ',';
  appendJsonNumber(json, "sf", profile.spreadingFactor);
  json += ',';
  appendJsonNumber(json, "tx_power", profile.txPowerDbm);
  json += ',';
  appendJsonNumber(json, "packet_interval_ms", app::profilePacketIntervalMs(profile));
  json += ',';
  appendJsonNumber(json, "window_s", selectedTestSeconds);
  json += ',';
  appendJsonNumber(json, "elapsed_s", appState.testElapsedMs() / 1000UL);
  json += ',';
  appendJsonNumber(json, "remaining_s", appState.testRemainingMs() / 1000UL);
  json += ',';
  appendJsonNumber(json, "progress", progress);
  json += ',';
  appendJsonFloat(json, "pdr", pdrPercent10 / 10.0F);
  json += ',';
  appendJsonFloat(json, "rssi", metrics.lastRssiDbm10 / 10.0F);
  json += ',';
  appendJsonFloat(json, "snr", metrics.lastSnrDb10 / 10.0F);
  json += ',';
  appendJsonNumber(json, "tx", metrics.txCount);
  json += ',';
  appendJsonNumber(json, "rx", metrics.rxCount);
  json += ',';
  appendJsonNumber(json, "missed", missedPackets);
  json += ',';
  appendJsonNumber(json, "rtt_ms", appState.lastRoundTripMs);
  json += ',';
  appendJsonNumber(json, "battery_mv", powerStatus.ready ? powerStatus.batteryVoltageMv : 0);
  json += ',';
  appendJsonString(json, "ssid", web.ssid());
  json += ',';
  appendJsonString(json, "ip", web.ipText());
  json += ',';
  appendJsonNumber(json, "clients", web.clientCount());
  json += ',';
  appendJsonBool(json, "range_active", rangeTest.active);
  json += ',';
  appendJsonBool(json, "range_done", rangeTest.done);
  json += ',';
  appendJsonNumber(json, "range_index", rangeTest.index + (rangeTest.active ? 1 : 0));
  json += ',';
  appendJsonNumber(json, "range_count", app::kRangeSweepProfileCount);
  json += ',';
  appendJsonNumber(json, "range_current_profile_id", rangeTest.currentProfileId);
  json += ',';
  appendJsonNumber(json, "range_best_profile_id", rangeTest.bestProfileId);
  json += ',';
  appendJsonString(json, "range_best_profile_name",
                   rangeTest.bestProfileId == 0 ? "--" : app::radioProfileById(rangeTest.bestProfileId).name);
  json += ',';
  json += "\"profiles\":[";
  for (size_t i = 0; i < app::kRadioProfileCount; ++i) {
    if (i > 0) {
      json += ',';
    }
    appendProfileJson(json, app::kRadioProfiles[i]);
  }
  json += ']';
  json += '}';
  return json;
}

String buildWebTestJson() {
  return buildWebStatusJson();
}

void appendResultEntryJson(String &json, const TestResultEntry &entry) {
  const app::RadioProfile &profile = app::radioProfileById(entry.profileId);
  json += '{';
  appendJsonNumber(json, "id", entry.id);
  json += ',';
  appendJsonNumber(json, "age_s", entry.endedMs == 0 ? 0 : (millis() - entry.endedMs) / 1000UL);
  json += ',';
  appendJsonNumber(json, "profile_id", entry.profileId);
  json += ',';
  appendJsonString(json, "profile_name", profile.name);
  json += ',';
  appendJsonFloat(json, "bandwidth", profile.bandwidthKhz);
  json += ',';
  appendJsonNumber(json, "sf", profile.spreadingFactor);
  json += ',';
  appendJsonNumber(json, "tx_power", profile.txPowerDbm);
  json += ',';
  appendJsonNumber(json, "window_s", entry.windowSeconds);
  json += ',';
  appendJsonBool(json, "local_known", entry.localKnown);
  json += ',';
  appendJsonBool(json, "local_passed", entry.localPassed);
  json += ',';
  appendJsonBool(json, "peer_known", entry.peerKnown);
  json += ',';
  appendJsonBool(json, "peer_passed", entry.peerPassed);
  json += ',';
  appendJsonFloat(json, "pdr", entry.pdrPercent10 / 10.0F);
  json += ',';
  appendJsonFloat(json, "rssi", entry.rssiDbm10 / 10.0F);
  json += ',';
  appendJsonFloat(json, "snr", entry.snrDb10 / 10.0F);
  json += ',';
  appendJsonNumber(json, "missed", entry.missedPackets);
  json += ',';
  appendJsonNumber(json, "rx", entry.rxCount);
  json += ',';
  appendJsonNumber(json, "tx", entry.txCount);
  json += ',';
  appendJsonNumber(json, "rtt_ms", entry.rttMs);
  json += '}';
}

String buildWebResultsJson() {
  String json;
  json.reserve(1400);
  json += '{';
  appendJsonNumber(json, "count", resultHistoryStored);
  json += ',';
  appendJsonNumber(json, "capacity", kResultHistoryCount);
  json += ',';
  json += "\"results\":[";
  for (uint8_t i = 0; i < resultHistoryStored; ++i) {
    const uint8_t index = (resultHistoryWriteIndex + kResultHistoryCount - 1 - i) % kResultHistoryCount;
    if (i > 0) {
      json += ',';
    }
    appendResultEntryJson(json, resultHistory[index]);
  }
  json += "]}";
  return json;
}

String actionResultJson(bool ok, const char *message) {
  String json;
  json.reserve(128);
  json += '{';
  appendJsonBool(json, "ok", ok);
  json += ',';
  appendJsonString(json, "message", message);
  json += '}';
  return json;
}

String handleWebAction(const char *action, int value) {
  if (strcmp(action, "profile") == 0) {
    if (testControlBusy()) {
      return actionResultJson(false, "test busy");
    }
    if (value < 0 || value > 255 || !app::isValidRadioProfileId(static_cast<uint8_t>(value))) {
      return actionResultJson(false, "invalid profile");
    }
    selectProfile(static_cast<uint8_t>(value));
    if (radio.metrics().ready) {
      confirmSelectedProfile();
    }
    drawDisplay();
    return actionResultJson(true, "profile selected");
  }

  if (strcmp(action, "range-test") == 0) {
    uint16_t seconds = selectedTestSeconds;
    if (isValidTestWindowSeconds(static_cast<uint16_t>(value))) {
      seconds = static_cast<uint16_t>(value);
    }
    const bool started = startRangeTest(seconds);
    drawDisplay();
    return actionResultJson(started, started ? "range started" : "range not started");
  }

  if (strcmp(action, "stop") == 0) {
    if (appState.testRunning()) {
      stopActiveTest();
    } else {
      cancelRangeTest();
    }
    drawDisplay();
    return actionResultJson(true, "stopped");
  }

  return actionResultJson(false, "unknown action");
}

void printBenchStatus(const char *prefix = "bench") {
  const app::RadioMetrics &metrics = radio.metrics();
  const bool showTestMetrics = appState.testRunning() || appState.testResultVisible();
  const uint16_t pdrPercent10 = showTestMetrics ? appState.currentTestPdrPercent10() : appState.shortWindow.pdrPercent10();
  const uint32_t missedPackets = showTestMetrics ? appState.currentTestMissedPackets() : appState.missedPackets;
  const app::RadioProfile &selected = settings.profile();
  const app::RadioProfile &active = radio.activeProfile();
  Serial.printf("%s,role=%s,node=%04X,peer=%04X,link=%s,display=%s,test=%s,profile=%u,active_profile=%u,bw=%.1f,sf=%u,tx_power=%d,window=%us,remaining=%lums,tx=%lu,rx=%lu,miss=%lu,pdr=%.1f,rssi=%.1f,snr=%.1f,rtt=%lums,radio=%s,range=%s,best=%u\n",
                prefix,
                settings.roleName(),
                app::localNodeId(),
                appState.peerNodeId,
                linkStateName(),
                displayStateName(),
                appState.testStateName(),
                selected.profileId,
                active.profileId,
                active.bandwidthKhz,
                selected.spreadingFactor,
                selected.txPowerDbm,
                selectedTestSeconds,
                static_cast<unsigned long>(appState.testRemainingMs()),
                static_cast<unsigned long>(metrics.txCount),
                static_cast<unsigned long>(metrics.rxCount),
                static_cast<unsigned long>(missedPackets),
                pdrPercent10 / 10.0F,
                metrics.lastRssiDbm10 / 10.0F,
                metrics.lastSnrDb10 / 10.0F,
                static_cast<unsigned long>(appState.lastRoundTripMs),
                radio.metrics().ready ? "ok" : "off",
                rangeTest.active ? "active" : (rangeTest.done ? "done" : "idle"),
                rangeTest.bestProfileId);
}

void printProfile(const app::RadioProfile &profile, const char *prefix = "profile") {
  Serial.printf("%s,id=%u,name=%s,freq=%.1f,bw=%.1fkHz,sf=%u,cr=%u,tx_power=%ddBm,airtime_ms=%lu,interval_ms=%lu,crc=%s\n",
                prefix,
                profile.profileId,
                profile.name,
                app::profileFrequencyMhz(profile),
                profile.bandwidthKhz,
                profile.spreadingFactor,
                profile.codingRate,
                profile.txPowerDbm,
                static_cast<unsigned long>(app::profileAirtimeMs(profile)),
                static_cast<unsigned long>(app::profilePacketIntervalMs(profile)),
                profile.crcEnabled ? "on" : "off");
}

void printProfileList() {
  Serial.println("profiles_begin");
  for (const app::RadioProfile &profile : app::kRadioProfiles) {
    printProfile(profile);
  }
  Serial.println("profiles_end");
}

bool parseProfileIdFromCommand(const String &command, uint8_t &profileId) {
  int spaceIndex = command.indexOf(' ');
  if (spaceIndex < 0) {
    return false;
  }
  String value = command.substring(spaceIndex + 1);
  value.trim();
  if (value.startsWith("set ")) {
    value = value.substring(4);
    value.trim();
  }
  if (value.length() == 0 || !isDigit(value[0])) {
    return false;
  }
  const int parsed = value.toInt();
  if (parsed < 0 || parsed > 255 || !app::isValidRadioProfileId(static_cast<uint8_t>(parsed))) {
    return false;
  }
  profileId = static_cast<uint8_t>(parsed);
  return true;
}

void printSelectedProfile() {
  printProfile(settings.profile(), "profile_selected");
  printProfile(radio.activeProfile(), "profile_active");
}

void handleSerialCommand(const char *line) {
  String command(line);
  command.trim();
  command.toLowerCase();
  if (command.length() == 0) {
    return;
  }

  if (command == "help" || command == "?") {
    Serial.println("commands: help, status, results, profiles, profile, profile <id>, profile apply, profile next, profile prev, test [10|30|60], range [10|30|60], stop, radio on, radio off, wifi on, wifi off, wifi status, screen main|test|wap|debug");
    return;
  }

  if (command == "status") {
    printBenchStatus();
    return;
  }

  if (command == "results") {
    Serial.println(buildWebResultsJson());
    return;
  }

  if (command == "profiles") {
    printProfileList();
    return;
  }

  if (command == "profile") {
    printSelectedProfile();
    return;
  }

  if (command == "profile apply") {
    Serial.println("[serial] profile apply");
    confirmSelectedProfile();
    printSelectedProfile();
    drawDisplay();
    return;
  }

  if (command == "profile next") {
    selectProfile(app::nextProfileId(settings.profileId()));
    printSelectedProfile();
    drawDisplay();
    return;
  }

  if (command == "profile prev" || command == "profile previous") {
    selectProfile(app::previousProfileId(settings.profileId()));
    printSelectedProfile();
    drawDisplay();
    return;
  }

  if (command.startsWith("profile ")) {
    uint8_t profileId = 0;
    if (!parseProfileIdFromCommand(command, profileId)) {
      Serial.printf("[serial] invalid profile command: %s\n", line);
      Serial.println("usage: profile <id>, profile apply, profile next, profile prev, profiles");
      return;
    }
    selectProfile(profileId);
    printSelectedProfile();
    drawDisplay();
    return;
  }

  if (command.startsWith("test") || command.startsWith("start")) {
    const uint16_t seconds = parseTestSeconds(command);
    selectedTestSeconds = seconds;
    appState.testWindowSeconds = seconds;
    Serial.printf("[serial] start test window=%us\n", seconds);
    cancelRangeTest();
    (void)beginProfileTest(settings.profileId(), selectedTestSeconds, settings.autoTestEnabled());
    printBenchStatus();
    return;
  }

  if (command.startsWith("range")) {
    const uint16_t seconds = parseTestSeconds(command);
    Serial.printf("[serial] start range window=%us\n", seconds);
    if (startRangeTest(seconds)) {
      printBenchStatus("range_start");
    } else {
      printBenchStatus("range_not_started");
    }
    return;
  }

  if (command == "stop") {
    Serial.println("[serial] stop test");
    stopActiveTest();
    printBenchStatus();
    return;
  }

  if (command == "radio on") {
    Serial.println("[serial] radio on");
    ensureRadioEnabledForAction();
    printBenchStatus();
    return;
  }

  if (command == "radio off") {
    Serial.println("[serial] radio off");
    if (radioUserEnabled) {
      toggleRadioFromUi();
    }
    printBenchStatus();
    return;
  }

  if (command == "wifi on" || command == "ap on") {
    if (!web.running()) {
      toggleWebApFromUi();
    } else {
      printWebStatus();
    }
    return;
  }

  if (command == "wifi off" || command == "ap off") {
    if (web.running()) {
      toggleWebApFromUi();
    } else {
      printWebStatus();
    }
    return;
  }

  if (command == "wifi status" || command == "ap status") {
    printWebStatus();
    return;
  }

  if (command == "screen main") {
    setScreen(app::UiScreen::Main);
    return;
  }
  if (command == "screen test") {
    setScreen(app::UiScreen::Test);
    return;
  }
  if (command == "screen wap" || command == "screen wifi") {
    setScreen(app::UiScreen::Wap);
    return;
  }
  if (command == "screen debug") {
    setScreen(app::UiScreen::Debug);
    return;
  }

  Serial.printf("[serial] unknown command: %s\n", line);
  Serial.println("commands: help, status, results, profiles, profile <id>, profile apply, test [10|30|60], range [10|30|60], stop, radio on, radio off, wifi on, wifi off");
}

void updateSerialCommands() {
  while (Serial.available() > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      serialCommandBuffer[serialCommandLength] = '\0';
      handleSerialCommand(serialCommandBuffer);
      serialCommandLength = 0;
      serialCommandBuffer[0] = '\0';
      continue;
    }
    if (serialCommandLength < sizeof(serialCommandBuffer) - 1) {
      serialCommandBuffer[serialCommandLength++] = c;
    }
  }
}

void drawDisplay() {
  const app::RadioMetrics &metrics = radio.metrics();
  const app::TouchPoint &touch = input.touch();
  const app::PowerStatus &powerStatus = power.status();
  const app::RadioProfile &profile = settings.profile();
  const bool showTestMetrics = appState.testRunning() || appState.testResultVisible();
  display.draw({
      currentScreen,
      settings.roleName(),
      displayStateName(),
      app::localNodeId(),
      appState.peerNodeId,
      metrics.txCount,
      metrics.rxCount,
      metrics.lastSeq,
      metrics.lastRssiDbm10,
      metrics.lastSnrDb10,
      appState.peerAgeMs(),
      radioUserEnabled,
      metrics.ready,
      metrics.lastError,
      input.touchReady(),
      touch.touched,
      touch.x,
      touch.y,
      powerStatus.ready,
      powerStatus.batteryVoltageMv,
      powerStatus.systemVoltageMv,
      profile.profileId,
      profile.frequencyMhz10,
      profile.bandwidthKhz,
      profile.spreadingFactor,
      profile.txPowerDbm,
      showTestMetrics ? appState.currentTestMissedPackets() : appState.missedPackets,
      appState.duplicatePackets,
      appState.lastRoundTripMs,
      appState.twoWayAgeMs(),
      showTestMetrics ? appState.currentTestPdrPercent10() : appState.shortWindow.pdrPercent10(),
      appState.longWindow.pdrPercent10(),
      appState.testStateName(),
      appState.testProfileId,
      appState.testElapsedMs(),
      appState.testRemainingMs(),
      settings.autoTestEnabled(),
      settings.hapticEnabled(),
      selectedTestSeconds,
      input.startStopRawHigh(),
      input.previousRawHigh(),
      input.nextRawHigh(),
      input.startStopPressCount(),
      input.previousPressCount(),
      input.nextPressCount(),
      digitalRead(app::kRadioBusyPin) == HIGH,
      digitalRead(app::kRadioIrqPin) == HIGH,
      digitalRead(app::kRadioCsPin) == HIGH,
      digitalRead(app::kRadioRstPin) == HIGH,
      web.running(),
      web.clientCount(),
      web.running() ? web.ssid() : webApSsid(),
      web.ipText(),
      app::kWifiApPassword,
  });
}

void setScreen(app::UiScreen screen) {
  currentScreen = screen;
  Serial.printf("[ui] screen=%s\n", app::uiScreenName(currentScreen));
  if (settings.hapticEnabled()) {
    haptic.buzz(90, 70);
  }
  drawDisplay();
  nextDisplayMs = millis() + app::kDisplayIntervalMs;
}

bool applyProfile(uint8_t profileId, bool persist) {
  if (!app::isValidRadioProfileId(profileId)) {
    Serial.printf("[profile] invalid profile id=%u\n", profileId);
    return false;
  }

  const app::RadioProfile &profile = app::radioProfileById(profileId);
  if (!radio.applyProfile(profile)) {
    Serial.printf("[profile] apply failed id=%u\n", profileId);
    return false;
  }

  settings.setProfileId(profileId, persist);
  Serial.printf("[profile] active id=%u %s\n", profile.profileId, profile.name);
  return true;
}

bool sendControlPacket(app::PacketType type,
                       uint16_t destination,
                       uint8_t profileId,
                       uint16_t seconds,
                       uint16_t result = 0) {
  if (!radioUserEnabled || !radio.metrics().ready) {
    return false;
  }

  const app::RadioProfile &profile = app::radioProfileById(profileId);
  app::Packet packet = app::makePacket(type,
                                       destination,
                                       appState.nextSequence(),
                                       settings.role(),
                                       profile,
                                       seconds);
  packet.reserved = result;
  const bool sent = radio.send(packet);
  if (sent) {
    appState.noteTransmit(packet.sequence);
    Serial.printf("[app] tx %s seq=%lu profile=%u window=%us result=%u\n",
                  app::packetTypeName(type),
                  static_cast<unsigned long>(packet.sequence),
                  profileId,
                  seconds,
                  result);
  }
  return sent;
}

void clearPendingProfileResult() {
  pendingResultProfileId = 0;
  pendingResultWindowSeconds = 0;
  pendingResultValue = 0;
  pendingResultSendsRemaining = 0;
  nextResultSendMs = 0;
  resultExchangeEndsMs = 0;
}

void scheduleProfileResultExchange(bool passed) {
  const uint32_t now = millis();
  const uint32_t firstSlotDelayMs = settings.role() == app::Role::Mobile ? 120UL : 520UL;
  const uint32_t repeatMs = app::profilePacketIntervalMs(app::radioProfileById(appState.testProfileId));
  pendingResultProfileId = appState.testProfileId;
  pendingResultWindowSeconds = appState.testWindowSeconds;
  pendingResultValue = passed ? 1 : 0;
  pendingResultSendsRemaining = app::kProfileResultRepeatCount;
  nextResultSendMs = now + firstSlotDelayMs;
  const uint32_t exchangeMs = firstSlotDelayMs + (repeatMs * app::kProfileResultRepeatCount) + 500UL;
  resultExchangeEndsMs = now + (exchangeMs > app::kProfileResultExchangeMs ? exchangeMs : app::kProfileResultExchangeMs);
}

void updateProfileResultExchange() {
  if (pendingResultProfileId == 0) {
    return;
  }

  const uint32_t now = millis();
  if (pendingResultSendsRemaining > 0 &&
      static_cast<int32_t>(now - nextResultSendMs) >= 0) {
    sendControlPacket(app::PacketType::ProfileResult,
                      appState.peerNodeId == 0 ? app::kBroadcastNode : appState.peerNodeId,
                      pendingResultProfileId,
                      pendingResultWindowSeconds,
                      pendingResultValue);
    --pendingResultSendsRemaining;
    const uint32_t repeatMs = app::profilePacketIntervalMs(app::radioProfileById(pendingResultProfileId));
    nextResultSendMs = now + (repeatMs > app::kProfileResultRepeatMs ? repeatMs : app::kProfileResultRepeatMs);
  }

  if (pendingResultSendsRemaining == 0 &&
      static_cast<int32_t>(now - resultExchangeEndsMs) >= 0) {
    clearPendingProfileResult();
    appState.requestProfileRecovery(walkingProfileId);
  }
}

bool beginProfileTest(uint8_t profileId, uint16_t seconds, bool adaptive) {
  if (!app::isValidRadioProfileId(profileId)) {
    Serial.printf("[test] invalid profile=%u\n", profileId);
    return false;
  }
  if (!isValidTestWindowSeconds(seconds)) {
    Serial.printf("[test] invalid window=%us\n", seconds);
    return false;
  }
  if (!ensureRadioEnabledForAction()) {
    Serial.println("[test] start failed, radio not ready");
    return false;
  }

  clearPendingProfileResult();
  if (adaptive) {
    appState.startAdaptiveTest(profileId, seconds);
  } else {
    appState.startManualTest(profileId, seconds);
  }

  sendControlPacket(app::PacketType::Probe, app::kBroadcastNode, profileId, seconds);
  sendControlPacket(app::PacketType::ProfileSet, app::kBroadcastNode, profileId, seconds);
  Serial.printf("[test] %s profile=%u window=%us change_in=%lums\n",
                adaptive ? "adaptive" : "manual",
                profileId,
                seconds,
                static_cast<unsigned long>(app::kProfileChangeDelayMs));
  return true;
}

bool startRangeTest(uint16_t seconds) {
  if (!isValidTestWindowSeconds(seconds)) {
    seconds = selectedTestSeconds;
  }
  if (testControlBusy()) {
    Serial.println("[range] start ignored, test already running");
    return false;
  }

  RangeTestState nextRange = {};
  nextRange.active = true;
  nextRange.windowSeconds = seconds;
  nextRange.currentProfileId = app::kRangeSweepProfileIds[0];
  Serial.printf("[range] start window=%us count=%u\n",
                seconds,
                static_cast<unsigned>(app::kRangeSweepProfileCount));
  if (!beginProfileTest(nextRange.currentProfileId, seconds, false)) {
    return false;
  }

  rangeTest = nextRange;
  selectedTestSeconds = seconds;
  appState.testWindowSeconds = seconds;
  return true;
}

void cancelRangeTest() {
  if (rangeTest.active || rangeTest.pendingNext) {
    Serial.println("[range] cancelled");
  }
  rangeTest.active = false;
  rangeTest.pendingNext = false;
}

void continueRangeTestIfReady() {
  if (!rangeTest.pendingNext ||
      pendingResultProfileId != 0 ||
      appState.pendingProfileId != 0 ||
      appState.testRunning()) {
    return;
  }
  if (rangeTest.nextStepDueMs != 0 &&
      static_cast<int32_t>(millis() - rangeTest.nextStepDueMs) < 0) {
    return;
  }

  rangeTest.pendingNext = false;
  rangeTest.nextStepDueMs = 0;
  if (!rangeTest.active) {
    return;
  }

  ++rangeTest.index;
  if (rangeTest.index >= app::kRangeSweepProfileCount) {
    rangeTest.active = false;
    rangeTest.done = true;
    Serial.println("[range] done no_stable_profile");
    return;
  }

  rangeTest.currentProfileId = app::kRangeSweepProfileIds[rangeTest.index];
  Serial.printf("[range] next index=%u/%u profile=%u\n",
                static_cast<unsigned>(rangeTest.index + 1),
                static_cast<unsigned>(app::kRangeSweepProfileCount),
                rangeTest.currentProfileId);
  if (!beginProfileTest(rangeTest.currentProfileId, rangeTest.windowSeconds, false)) {
    rangeTest.active = false;
    rangeTest.done = true;
    Serial.println("[range] done start_failed");
  }
}

void stopOrRecoverTest() {
  if (!appState.testRunning()) {
    cancelRangeTest();
    (void)beginProfileTest(settings.profileId(), selectedTestSeconds, settings.autoTestEnabled());
    return;
  }

  cancelRangeTest();
  clearPendingProfileResult();
  appState.startRecovery(walkingProfileId);
  Serial.printf("[test] stop requested, recovering profile=%u\n", walkingProfileId);
}

void stopActiveTest() {
  if (!appState.testRunning()) {
    Serial.println("[test] stop ignored, no active test");
    cancelRangeTest();
    return;
  }

  cancelRangeTest();
  clearPendingProfileResult();
  appState.startRecovery(walkingProfileId);
  Serial.printf("[test] stop requested, recovering profile=%u\n", walkingProfileId);
}

void selectProfile(uint8_t profileId) {
  if (!app::isValidRadioProfileId(profileId)) {
    return;
  }

  settings.setProfileId(profileId, true);
  walkingProfileId = profileId;
  appState.testProfileId = profileId;
  const app::RadioProfile &profile = app::radioProfileById(profileId);
  Serial.printf("[ui] selected profile=%u %s\n", profile.profileId, profile.name);
}

void confirmSelectedProfile() {
#if APP_SMOKE_TEST
  Serial.printf("[ui] selected profile=%u\n", settings.profileId());
#else
  applyProfile(settings.profileId(), true);
#endif
}

void handlePrimaryTouchAction() {
  if (currentScreen == app::UiScreen::Main) {
    toggleRadioFromUi();
    return;
  }

  if (currentScreen == app::UiScreen::Test) {
    stopOrRecoverTest();
    return;
  }

  if (currentScreen == app::UiScreen::Wap) {
    toggleWebApFromUi();
    return;
  }

  if (currentScreen == app::UiScreen::Debug) {
    if (!radio.metrics().ready) {
      ensureRadioEnabledForAction();
    } else {
      settings.setHapticEnabled(!settings.hapticEnabled());
      Serial.printf("[ui] haptic=%s\n", settings.hapticEnabled() ? "on" : "off");
    }
  }
}

void handleTouchControls() {
  const app::TouchPoint &touch = input.touch();
  if (!touch.touched || static_cast<int32_t>(millis() - lastTouchActionMs) < 0) {
    return;
  }

  lastTouchActionMs = millis() + 450;
  const uint16_t x = touch.x;
  const uint16_t y = touch.y;

  constexpr uint16_t col = app::kDisplayWidth / 3;

  if (y >= app::kFooterY) {
    if (x < app::kDisplayWidth / 2) {
      setScreen(app::previousUiScreen(currentScreen));
    } else {
      setScreen(app::nextUiScreen(currentScreen));
    }
    return;
  } else if (currentScreen == app::UiScreen::Test &&
             !appState.testRunning() &&
             y >= app::kDurationButtonY &&
             y < app::kDurationButtonY + app::kDurationButtonH) {
    if (x < col) {
      selectedTestSeconds = app::kQuickTestSeconds;
    } else if (x < col * 2) {
      selectedTestSeconds = app::kDefaultTestSeconds;
    } else {
      selectedTestSeconds = app::kConfirmTestSeconds;
    }
    appState.testWindowSeconds = selectedTestSeconds;
    Serial.printf("[ui] test window=%us\n", selectedTestSeconds);
    drawDisplay();
  } else if (x >= app::kPrimaryButtonX &&
             x < app::kPrimaryButtonX + app::kPrimaryButtonW &&
             y >= app::kPrimaryButtonY &&
             y < app::kPrimaryButtonY + app::kPrimaryButtonH) {
    handlePrimaryTouchAction();
  } else {
    return;
  }

  if (settings.hapticEnabled()) {
    haptic.buzz(120, 90);
  }
}

void sendBeaconIfDue() {
  if (!radioUserEnabled || !radio.metrics().ready) {
    return;
  }
  if (settings.role() != app::Role::Entrance) {
    return;
  }

  if (static_cast<int32_t>(millis() - nextBeaconMs) < 0) {
    return;
  }

  app::Packet beacon = app::makePacket(app::PacketType::Beacon,
                                       app::kBroadcastNode,
                                       appState.nextSequence(),
                                       settings.role(),
                                       settings.profile(),
                                       appState.testWindowSeconds);
  if (radio.send(beacon)) {
    appState.noteTransmit(beacon.sequence);
    Serial.printf("[app] beacon seq=%lu\n", static_cast<unsigned long>(beacon.sequence));
  }
  nextBeaconMs = millis() + (appState.testRunning()
                                 ? app::profilePacketIntervalMs(radio.activeProfile())
                                 : app::kBeaconIntervalMs);
}

void sendAck(const app::Packet &packet) {
  if (settings.role() != app::Role::Mobile) {
    return;
  }

  app::Packet ack = app::makePacket(app::PacketType::Ack,
                                    packet.sourceNode,
                                    packet.sequence,
                                    settings.role(),
                                    settings.profile(),
                                    appState.testWindowSeconds);
  ack.rssiDbm10 = radio.metrics().lastRssiDbm10;
  ack.snrDb10 = radio.metrics().lastSnrDb10;
  if (radio.send(ack)) {
    appState.noteAckSent();
    Serial.printf("[app] ack seq=%lu to=%04X\n",
                  static_cast<unsigned long>(ack.sequence),
                  ack.destinationNode);
  }
}

void handlePacket(const app::Packet &packet) {
  if (packet.version != app::kProtocolVersion || !app::isPacketForThisNode(packet)) {
    return;
  }

  const bool wasLost = strcmp(linkStateName(), "LOST") == 0;
  const app::PacketType type = static_cast<app::PacketType>(packet.packetType);
  appState.notePeerPacket(packet);

  const bool packetControlsTestWindow =
      type == app::PacketType::Probe ||
      type == app::PacketType::ProfileSet;
  const bool validTestWindow = isValidTestWindowSeconds(packet.testWindowSeconds);
  const bool validControlProfile = app::isValidRadioProfileId(packet.profileId);
  if (packetControlsTestWindow && validTestWindow) {
    appState.testWindowSeconds = packet.testWindowSeconds;
    selectedTestSeconds = packet.testWindowSeconds;
  }
  if (settings.role() == app::Role::Entrance && type == app::PacketType::Ack) {
    appState.noteAck(packet);
  }
  if (type == app::PacketType::ProfileResult) {
    const bool peerPassed = packet.reserved == 1;
    notePeerTestResult(packet.profileId, packet.testWindowSeconds, peerPassed);
    Serial.printf("[test] peer result=%s profile=%u\n", peerPassed ? "PASS" : "FAIL", packet.profileId);
  }

  Serial.printf("[app] rx %s seq=%lu from=%04X missed=%lu rtt=%lums two_way_age=%lums rssi=%.1f snr=%.1f\n",
                app::packetTypeName(type),
                static_cast<unsigned long>(packet.sequence),
                packet.sourceNode,
                static_cast<unsigned long>(appState.missedPackets),
                static_cast<unsigned long>(appState.lastRoundTripMs),
                static_cast<unsigned long>(appState.twoWayAgeMs()),
                radio.metrics().lastRssiDbm10 / 10.0F,
                radio.metrics().lastSnrDb10 / 10.0F);

  if (settings.role() == app::Role::Mobile && type == app::PacketType::Beacon) {
    if (wasLost && settings.hapticEnabled()) {
      haptic.buzz(120, 120);
    }
    sendAck(packet);
  }
  if (type == app::PacketType::Probe && settings.role() == app::Role::Entrance) {
    if (!validControlProfile || !validTestWindow) {
      Serial.printf("[test] rejected probe profile=%u window=%us\n", packet.profileId, packet.testWindowSeconds);
      return;
    }
    appState.startManualTest(packet.profileId, packet.testWindowSeconds);
    sendControlPacket(app::PacketType::ProfileSet, packet.sourceNode, packet.profileId, packet.testWindowSeconds);
  }
  if (type == app::PacketType::ProfileSet) {
    if (!validControlProfile || !validTestWindow) {
      Serial.printf("[test] rejected profile_set profile=%u window=%us\n", packet.profileId, packet.testWindowSeconds);
      return;
    }
    appState.startManualTest(packet.profileId, packet.testWindowSeconds);
  }
}

void updateLossAlert() {
  if (settings.role() != app::Role::Mobile || !settings.hapticEnabled()) {
    return;
  }

  const bool lost = strcmp(linkStateName(), "LOST") == 0;
  const bool linked = strcmp(linkStateName(), "STABLE") == 0 || strcmp(linkStateName(), "TWO-WAY") == 0;
  const bool canBuzz = static_cast<int32_t>(millis() - nextLostBuzzMs) >= 0;
  if (((appState.wasLinked && !linked) || lost) && canBuzz) {
    haptic.buzz(220, 500);
    nextLostBuzzMs = millis() + app::kHapticLostCooldownMs;
  }
  appState.wasLinked = linked;
}

void updateInput() {
  input.update();
  if (input.previousScreenPressed()) {
    setScreen(app::previousUiScreen(currentScreen));
  }
  if (input.nextScreenPressed()) {
    setScreen(app::nextUiScreen(currentScreen));
  }
  if (input.startStopPressed()) {
    haptic.buzz(180, 120);
#if APP_SMOKE_TEST
    Serial.println("[input] start/stop button pressed");
#else
    handlePrimaryTouchAction();
#endif
  }
  handleTouchControls();
}

void updateProfileTest() {
  if (appState.testState == app::TestState::PendingProfileChange &&
      appState.pendingProfileId != 0 &&
      static_cast<int32_t>(millis() - appState.profileChangeDueMs) >= 0) {
    if (applyProfile(appState.pendingProfileId, false)) {
      appState.markProfileApplied(settings.profileId());
      Serial.printf("[test] running %s profile=%u window=%us\n",
                    appState.testStateName(),
                    appState.testProfileId,
                    appState.testWindowSeconds);
    } else {
      appState.markTestFailed();
      appState.startRecovery(app::kRecoveryProfileId);
    }
  }

  if ((appState.testState == app::TestState::RunningManual ||
       appState.testState == app::TestState::RunningAdaptive) &&
      appState.testWindowElapsed()) {
    const bool passed = appState.currentTestPassing();
    if (passed) {
      appState.markTestPassed();
    } else {
      appState.markTestFailed();
    }

    recordLocalTestResult(passed);
    scheduleProfileResultExchange(passed);
    Serial.printf("[test] %s profile=%u pdr=%.1f missed=%lu rtt=%lums\n",
                  passed ? "PASS" : "FAIL",
                  appState.testProfileId,
                  appState.currentTestPdrPercent10() / 10.0F,
                  static_cast<unsigned long>(appState.currentTestMissedPackets()),
                  static_cast<unsigned long>(appState.lastRoundTripMs));
    printBenchStatus(passed ? "bench_result_pass" : "bench_result_fail");

    if (rangeTest.active) {
      if (passed) {
        rangeTest.bestProfileId = appState.testProfileId;
        rangeTest.active = false;
        rangeTest.done = true;
        rangeTest.pendingNext = false;
        Serial.printf("[range] done best_profile=%u %s\n",
                      rangeTest.bestProfileId,
                      app::radioProfileById(rangeTest.bestProfileId).name);
      } else {
        rangeTest.pendingNext = true;
        Serial.printf("[range] failed profile=%u, will try next\n", appState.testProfileId);
      }
    } else if (appState.testState == app::TestState::Passed && appState.adaptiveEnabled) {
      uint8_t nextProfileId = app::nextLowerPowerProfileId(appState.testProfileId);
      if (nextProfileId == appState.testProfileId) {
        nextProfileId = app::nextLowerSfProfileId(appState.testProfileId);
      }
      if (nextProfileId != appState.testProfileId) {
        (void)beginProfileTest(nextProfileId, appState.testWindowSeconds, true);
        return;
      }
    }

  }

  updateProfileResultExchange();

  if (appState.testState == app::TestState::Recovering &&
      appState.pendingProfileId != 0 &&
      static_cast<int32_t>(millis() - appState.profileChangeDueMs) >= 0) {
    applyProfile(appState.pendingProfileId, false);
    appState.pendingProfileId = 0;
    appState.recoveryDueMs = 0;
    appState.testState = app::TestState::Idle;
    Serial.printf("[test] recovery profile=%u\n", settings.profileId());
    if (rangeTest.pendingNext) {
      rangeTest.nextStepDueMs = millis() + 5000UL;
    }
    continueRangeTestIfReady();
  }

  if (appState.testResultVisible() &&
      appState.pendingProfileId != 0 &&
      static_cast<int32_t>(millis() - appState.profileChangeDueMs) >= 0) {
    applyProfile(appState.pendingProfileId, false);
    appState.pendingProfileId = 0;
    appState.recoveryDueMs = 0;
    Serial.printf("[test] result held=%s recovery profile=%u\n",
                  appState.testStateName(),
                  settings.profileId());
    if (rangeTest.pendingNext) {
      rangeTest.nextStepDueMs = millis() + 5000UL;
    }
    continueRangeTestIfReady();
  }

  if (appState.testRunning() &&
      appState.recoveryDueMs != 0 &&
      static_cast<int32_t>(millis() - appState.recoveryDueMs) >= 0) {
    appState.startRecovery(walkingProfileId);
  }

  continueRangeTestIfReady();
}

#if APP_SMOKE_TEST
void printTouchEventIfNeeded() {
  const app::TouchPoint &touch = input.touch();
  if (!touch.touched || static_cast<int32_t>(millis() - nextTouchLogMs) < 0) {
    return;
  }

  Serial.printf("touch,touched=1,touch_x=%u,touch_y=%u,pressure=%u,fingers=%u\n",
                touch.x,
                touch.y,
                touch.pressure,
                touch.fingers);
  nextTouchLogMs = millis() + 200;
}

void drawSmokeDisplay(bool displayReady) {
  if (!displayReady) {
    return;
  }

  const app::RadioProfile &profile = settings.profile();
  display.draw({
      currentScreen,
      "SMOKE",
      psramFound() ? "LINK" : "STALE",
      app::localNodeId(),
      0,
      0,
      0,
      millis() / 1000,
      0,
      0,
      millis(),
      true,
      true,
      0,
      input.touchReady(),
      input.touch().touched,
      input.touch().x,
      input.touch().y,
      power.status().ready,
      power.status().batteryVoltageMv,
      power.status().systemVoltageMv,
      profile.profileId,
      profile.frequencyMhz10,
      profile.bandwidthKhz,
      profile.spreadingFactor,
      profile.txPowerDbm,
      0,
      0,
      0,
      0,
      0,
      0,
      appState.testStateName(),
      appState.testProfileId,
      0,
      0,
      settings.autoTestEnabled(),
      settings.hapticEnabled(),
      selectedTestSeconds,
      input.startStopRawHigh(),
      input.previousRawHigh(),
      input.nextRawHigh(),
      input.startStopPressCount(),
      input.previousPressCount(),
      input.nextPressCount(),
      digitalRead(app::kRadioBusyPin) == HIGH,
      digitalRead(app::kRadioIrqPin) == HIGH,
      digitalRead(app::kRadioCsPin) == HIGH,
      digitalRead(app::kRadioRstPin) == HIGH,
      false,
      0,
      webApSsid(),
      "0.0.0.0",
      app::kWifiApPassword,
  });
}
#endif

#if APP_RADIO_SMOKE_TEST
void drawRadioSmokeDisplay(bool displayReady) {
  if (!displayReady) {
    return;
  }

  const app::RadioMetrics &metrics = radio.metrics();
  const app::TouchPoint &touch = input.touch();
  const app::PowerStatus &powerStatus = power.status();
  const app::RadioProfile &profile = settings.profile();
  display.draw({
      currentScreen,
      "RADIO",
      radioSmokeLinkState,
      app::localNodeId(),
      0,
      metrics.txCount,
      metrics.rxCount,
      millis() / 1000,
      metrics.lastRssiDbm10,
      metrics.lastSnrDb10,
      millis(),
      true,
      metrics.ready,
      metrics.lastError,
      input.touchReady(),
      touch.touched,
      touch.x,
      touch.y,
      powerStatus.ready,
      powerStatus.batteryVoltageMv,
      powerStatus.systemVoltageMv,
      profile.profileId,
      profile.frequencyMhz10,
      profile.bandwidthKhz,
      profile.spreadingFactor,
      profile.txPowerDbm,
      0,
      0,
      0,
      0,
      0,
      0,
      "SMOKE",
      profile.profileId,
      0,
      0,
      settings.autoTestEnabled(),
      settings.hapticEnabled(),
      selectedTestSeconds,
      input.startStopRawHigh(),
      input.previousRawHigh(),
      input.nextRawHigh(),
      input.startStopPressCount(),
      input.previousPressCount(),
      input.nextPressCount(),
      digitalRead(app::kRadioBusyPin) == HIGH,
      digitalRead(app::kRadioIrqPin) == HIGH,
      digitalRead(app::kRadioCsPin) == HIGH,
      digitalRead(app::kRadioRstPin) == HIGH,
      false,
      0,
      webApSsid(),
      "0.0.0.0",
      app::kWifiApPassword,
  });
}

void printRadioSmokeStatus(const char *stage) {
  const app::RadioMetrics &metrics = radio.metrics();
  const app::RadioProfile &profile = settings.profile();
  Serial.printf("radio_smoke,stage=%s,time_ms=%lu,state=%s,ready=%u,err=%d,busy=%u,irq=%u,cs=%u,rst=%u,profile=%u,freq=%.1f,sf=%u,tx_power=%d\n",
                stage,
                static_cast<unsigned long>(millis()),
                radioSmokeLinkState,
                metrics.ready ? 1 : 0,
                metrics.lastError,
                digitalRead(app::kRadioBusyPin) == HIGH ? 1 : 0,
                digitalRead(app::kRadioIrqPin) == HIGH ? 1 : 0,
                digitalRead(app::kRadioCsPin) == HIGH ? 1 : 0,
                digitalRead(app::kRadioRstPin) == HIGH ? 1 : 0,
                profile.profileId,
                app::profileFrequencyMhz(profile),
                profile.spreadingFactor,
                profile.txPowerDbm);
}

void setRadioSmokeScreen(app::UiScreen screen) {
  currentScreen = screen;
  Serial.printf("[radio-smoke] screen=%s\n", app::uiScreenName(currentScreen));
  if (settings.hapticEnabled()) {
    haptic.buzz(90, 70);
  }
  drawRadioSmokeDisplay(display.ready());
  nextDisplayMs = millis() + app::kDisplayIntervalMs;
}

void updateRadioSmokeInput() {
  input.update();
  if (input.previousScreenPressed()) {
    setRadioSmokeScreen(app::previousUiScreen(currentScreen));
  }
  if (input.nextScreenPressed()) {
    setRadioSmokeScreen(app::nextUiScreen(currentScreen));
  }
  if (input.startStopPressed()) {
    Serial.println("[radio-smoke] BOOT button pressed");
    if (settings.hapticEnabled()) {
      haptic.buzz(160, 120);
    }
  }
}

void runRadioSmokeSetup(bool displayReady) {
  const app::RadioProfile &profile = settings.profile();

  currentScreen = app::UiScreen::Main;
  radioSmokeLinkState = "PREFLIGHT";
  radioSmokeDone = false;
  radioSmokeOk = false;

  Serial.println();
  Serial.println("T-Display S3 Pro LR1121 radio smoke test");
  Serial.printf("node=%04X profile=%u %.1fMHz BW%.1fk SF%u CR%u %ddBm CRC=%s\n",
                app::localNodeId(),
                profile.profileId,
                app::profileFrequencyMhz(profile),
                profile.bandwidthKhz,
                profile.spreadingFactor,
                profile.codingRate,
                profile.txPowerDbm,
                profile.crcEnabled ? "on" : "off");

  haptic.buzz(120, 110);
  drawRadioSmokeDisplay(displayReady);
  printRadioSmokeStatus("preflight-start");

  if (!radio.preflight(app::kRadioBusyStartupTimeoutMs)) {
    radioSmokeLinkState = "RADIO ERR";
    radioSmokeDone = true;
    radioSmokeOk = false;
    drawRadioSmokeDisplay(displayReady);
    printRadioSmokeStatus("preflight-fail");
    haptic.buzz(220, 260);
    nextDisplayMs = millis() + app::kDisplayIntervalMs;
    nextSerialStatusMs = millis() + app::kSerialStatusIntervalMs;
    return;
  }

  printRadioSmokeStatus("preflight-ok");
  radioSmokeLinkState = "LR1121 BEGIN";
  if (displayReady) {
    display.drawBoot("LR1121 BEGIN");
  }
  printRadioSmokeStatus("begin-start");
  delay(150);

  radioSmokeOk = radio.begin(profile);
  radioSmokeDone = true;
  radioSmokeLinkState = radioSmokeOk ? "RADIO OK" : "RADIO ERR";

  printRadioSmokeStatus(radioSmokeOk ? "begin-ok" : "begin-fail");
  haptic.buzz(radioSmokeOk ? 120 : 220, radioSmokeOk ? 120 : 280);
  drawRadioSmokeDisplay(displayReady);

  nextDisplayMs = millis() + app::kDisplayIntervalMs;
  nextSerialStatusMs = millis() + app::kSerialStatusIntervalMs;
}
#endif

}  // namespace

void setup() {
  Serial.begin(app::kSerialBaud);
  waitForSerial();
  Serial.println();
  Serial.println("[boot] setup start");

  Serial.println("[boot] haptic begin");
  haptic.begin();
  Serial.println("[boot] radio pins prepare");
  radio.preparePins();
  Serial.println("[boot] input begin");
  input.begin();
  Serial.println("[boot] power begin");
  const bool powerReady = power.begin();
  Serial.println("[boot] settings begin");
  const bool settingsReady = settings.begin();
  walkingProfileId = settings.profileId();
  Serial.println("[boot] wifi off");
  web.stop();
  Serial.println("[boot] display begin");
  const bool displayReady = display.begin();
  if (displayReady) {
    display.drawBoot("starting radio");
  }
  Serial.println("[boot] state begin");
  appState.begin();
  appState.testProfileId = settings.profileId();
  appState.testWindowSeconds = selectedTestSeconds;

#if APP_SMOKE_TEST
  Serial.println();
  Serial.println("T-Display S3 Pro LR1121 smoke sanity test");
  Serial.printf("node=%04X chip=%s cpu=%uMHz flash=%lu psram=%s display=%s touch=%s power=%s\n",
                app::localNodeId(),
                ESP.getChipModel(),
                ESP.getCpuFreqMHz(),
                static_cast<unsigned long>(ESP.getFlashChipSize()),
                psramFound() ? "yes" : "no",
                displayReady ? "ok" : "failed",
                input.touchReady() ? "ok" : "failed",
                powerReady ? "ok" : "failed");
  haptic.buzz(140, 120);
  drawSmokeDisplay(displayReady);
  nextDisplayMs = millis() + app::kDisplayIntervalMs;
  nextSerialStatusMs = millis() + app::kSerialStatusIntervalMs;
  return;
#elif APP_RADIO_SMOKE_TEST
  runRadioSmokeSetup(displayReady);
  return;
#else
  bool radioReady = false;
  Serial.println("[boot] app draw before radio");
  printBootInfo(displayReady, radioReady, powerReady, settingsReady);
  if (displayReady) {
    drawDisplay();
  }

  if (app::kRadioAutoStart) {
    radioStartAttempted = true;
    Serial.println("[boot] radio preflight");
    if (radio.preflight(app::kRadioBusyStartupTimeoutMs)) {
      Serial.println("[boot] radio begin");
      radioReady = radio.begin(settings.profile());
    } else {
      Serial.println("[boot] radio skipped");
    }
  } else {
    Serial.println("[boot] radio auto-start disabled");
  }
  Serial.println("[boot] app ready");

  printBootInfo(displayReady, radioReady, powerReady, settingsReady);
  if (displayReady) {
    drawDisplay();
  }

  nextBeaconMs = millis() + 1000;
  nextDisplayMs = millis();
  nextSerialStatusMs = millis() + app::kSerialStatusIntervalMs;
#endif
}

void loop() {
#if APP_SMOKE_TEST
  updateInput();
  printTouchEventIfNeeded();
  haptic.update();
  power.update();

  if (static_cast<int32_t>(millis() - nextDisplayMs) >= 0) {
    drawSmokeDisplay(display.ready());
    nextDisplayMs = millis() + app::kDisplayIntervalMs;
  }

  if (static_cast<int32_t>(millis() - nextSerialStatusMs) >= 0) {
    const app::TouchPoint &touch = input.touch();
    Serial.printf("smoke,time_ms=%lu,heap=%lu,psram=%lu,touch_ready=%u,touched=%u,touch_x=%u,touch_y=%u,power_ready=%u,battery_mv=%u,system_mv=%u\n",
                  static_cast<unsigned long>(millis()),
                  static_cast<unsigned long>(ESP.getFreeHeap()),
                  static_cast<unsigned long>(ESP.getFreePsram()),
                  input.touchReady() ? 1 : 0,
                  touch.touched ? 1 : 0,
                  touch.touched ? touch.x : 0,
                  touch.touched ? touch.y : 0,
                  power.status().ready ? 1 : 0,
                  power.status().batteryVoltageMv,
                  power.status().systemVoltageMv);
    nextSerialStatusMs = millis() + app::kSerialStatusIntervalMs;
  }
  return;
#elif APP_RADIO_SMOKE_TEST
  updateRadioSmokeInput();
  haptic.update();
  power.update();

  if (static_cast<int32_t>(millis() - nextDisplayMs) >= 0) {
    drawRadioSmokeDisplay(display.ready());
    nextDisplayMs = millis() + app::kDisplayIntervalMs;
  }

  if (static_cast<int32_t>(millis() - nextSerialStatusMs) >= 0) {
    printRadioSmokeStatus(radioSmokeDone ? (radioSmokeOk ? "heartbeat-ok" : "heartbeat-fail") : "heartbeat");
    nextSerialStatusMs = millis() + app::kSerialStatusIntervalMs;
  }
  return;
#else
  updateInput();
  updateSerialCommands();
  web.update();
  power.update();

  app::Packet packet = {};
  if (radioUserEnabled && radio.receive(packet)) {
    handlePacket(packet);
  }

  updateProfileTest();
  sendBeaconIfDue();
  updateLossAlert();
  haptic.update();

  if (static_cast<int32_t>(millis() - nextDisplayMs) >= 0) {
    drawDisplay();
    nextDisplayMs = millis() + app::kDisplayIntervalMs;
  }

  if (static_cast<int32_t>(millis() - nextSerialStatusMs) >= 0) {
    printCsvStatus();
    nextSerialStatusMs = millis() + app::kSerialStatusIntervalMs;
  }
#endif
}
