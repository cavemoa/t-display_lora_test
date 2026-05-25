#pragma once

#include <Arduino.h>

#ifndef APP_SMOKE_TEST
#define APP_SMOKE_TEST 0
#endif

#ifndef APP_RADIO_SMOKE_TEST
#define APP_RADIO_SMOKE_TEST 0
#endif

#ifndef APP_RADIO_RX_ENABLED
#define APP_RADIO_RX_ENABLED 0
#endif

#ifndef APP_RADIO_AUTO_START
#define APP_RADIO_AUTO_START 0
#endif

#ifndef APP_RADIO_UI_START_ALLOWED
#define APP_RADIO_UI_START_ALLOWED 1
#endif

#ifndef APP_RADIO_FORCE_HP_PA
#define APP_RADIO_FORCE_HP_PA 1
#endif

#ifndef APP_RADIO_RX_BOOSTED
#define APP_RADIO_RX_BOOSTED 1
#endif

namespace app {

enum class Role : uint8_t {
  Entrance = 1,
  Mobile = 2,
};

#if APP_ROLE_ENTRANCE
constexpr Role kRole = Role::Entrance;
constexpr const char *kRoleName = "ENTRANCE";
#else
constexpr Role kRole = Role::Mobile;
constexpr const char *kRoleName = "MOBILE";
#endif

constexpr uint32_t kSerialBaud = 115200;
constexpr const char *kFirmwareUiTag = "UI4";
constexpr const char *kWifiApPassword = "cavelink";

constexpr uint8_t kBootButtonPin = 0;
constexpr uint8_t kScreenPreviousButtonPin = 12;
constexpr uint8_t kScreenNextButtonPin = 16;

constexpr uint16_t kDisplayWidth = 222;
constexpr uint16_t kDisplayHeight = 480;
constexpr uint8_t kDisplayCsPin = 39;
constexpr uint8_t kDisplayDcPin = 9;
constexpr uint8_t kDisplayRstPin = 47;
constexpr uint8_t kDisplayBacklightPin = 48;

constexpr uint8_t kHapticPowerEnablePin = 42;
constexpr uint8_t kHapticMotorPin = 45;
constexpr uint8_t kHapticPwmChannel = 2;
constexpr uint32_t kHapticPwmFrequency = 12000;
constexpr uint8_t kHapticPwmResolution = 8;

constexpr uint8_t kI2cSdaPin = 5;
constexpr uint8_t kI2cSclPin = 6;

constexpr uint8_t kTouchAddress = 0x5A;
constexpr uint8_t kTouchResetPin = 13;
constexpr uint8_t kTouchInterruptPin = 21;

constexpr uint8_t kPowerAddress = 0x6A;

constexpr uint8_t kRadioBusyPin = 46;
constexpr uint8_t kRadioIrqPin = 40;
constexpr uint8_t kRadioSclkPin = 18;
constexpr uint8_t kRadioMosiPin = 17;
constexpr uint8_t kRadioMisoPin = 8;
constexpr uint8_t kRadioCsPin = 7;
constexpr uint8_t kRadioRstPin = 10;

constexpr float kRadioFrequencyMhz = 915.0F;
constexpr float kRadioBandwidthKhz = 500.0F;
constexpr uint8_t kRadioSpreadingFactor = 9;
constexpr uint8_t kRadioCodingRate = 6;
constexpr uint8_t kRadioSyncWord = 0xAB;
constexpr int8_t kRadioTxPowerDbm = 20;
constexpr int8_t kRadioMaxTxPowerDbm = 20;
constexpr uint16_t kRadioPreambleLength = 16;
constexpr bool kRadioCrcEnabled = true;
constexpr float kRadioTcxoVoltage = 3.0F;
constexpr bool kRadioAutoStart = APP_RADIO_AUTO_START != 0;
constexpr bool kRadioUiStartAllowed = APP_RADIO_UI_START_ALLOWED != 0;
constexpr bool kRadioRxEnabled = APP_RADIO_RX_ENABLED != 0;
constexpr bool kRadioForceHighPowerPa = APP_RADIO_FORCE_HP_PA != 0;
constexpr bool kRadioRxBoosted = APP_RADIO_RX_BOOSTED != 0;

constexpr uint32_t kBeaconIntervalMs = 5000;
constexpr uint32_t kTestPacketIntervalMs = 1000;
constexpr uint32_t kLinkWarnMs = 10000;
constexpr uint32_t kLinkLostMs = 15000;
constexpr uint32_t kStableWindowMs = 30000;
constexpr uint16_t kStablePdrPercent10 = 850;
constexpr uint32_t kDisplayIntervalMs = 1000;
constexpr uint32_t kSerialStatusIntervalMs = 5000;
constexpr uint32_t kProfileChangeDelayMs = 3000;
constexpr uint32_t kProfileRecoveryMs = 90000;
constexpr uint32_t kProfileResultExchangeMs = 3500;
constexpr uint32_t kProfileResultRepeatMs = 800;
constexpr uint8_t kProfileResultRepeatCount = 3;
constexpr uint32_t kShortPdrWindowMs = 30000;
constexpr uint32_t kLongPdrWindowMs = 300000;
constexpr uint32_t kHapticLostCooldownMs = 10000;
constexpr uint32_t kRadioBusyStartupTimeoutMs = 3000;

constexpr uint16_t kQuickTestSeconds = 10;
constexpr uint16_t kDefaultTestSeconds = 30;
constexpr uint16_t kConfirmTestSeconds = 60;

}  // namespace app
