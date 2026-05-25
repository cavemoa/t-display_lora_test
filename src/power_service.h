#pragma once

#include <Arduino.h>
#include <Wire.h>
#include "config.h"
#include "i2c_helpers.h"

namespace app {

struct PowerStatus {
  bool ready = false;
  uint8_t deviceId = 0;
  uint16_t inputVoltageMv = 0;
  uint16_t batteryVoltageMv = 0;
  uint16_t systemVoltageMv = 0;
  uint16_t chargeCurrentMa = 0;
  bool busConnected = false;
  bool powerGood = false;
  uint8_t chargeStatus = 0;
};

class PowerService {
 public:
  bool begin() {
    Wire.begin(kI2cSdaPin, kI2cSclPin);

    if (!initializeSy6970()) {
      status_.ready = false;
      return false;
    }

    uint8_t id = 0;
    status_.ready = i2cRead8(kPowerAddress, kRegDeviceId, id);
    status_.deviceId = id;
    update();
    return status_.ready;
  }

  void update() {
    if (!status_.ready) {
      return;
    }

    uint8_t reg = 0;
    if (i2cRead8(kPowerAddress, kRegInputVoltage, reg)) {
      status_.inputVoltageMv = 2600 + ((reg & 0x7F) * 100);
      status_.busConnected = (reg & 0x80) != 0;
    }
    if (i2cRead8(kPowerAddress, kRegBatteryVoltage, reg)) {
      status_.batteryVoltageMv = 2304 + ((reg & 0x7F) * 20);
    }
    if (i2cRead8(kPowerAddress, kRegSystemVoltage, reg)) {
      status_.systemVoltageMv = 2304 + ((reg & 0x7F) * 20);
    }
    if (i2cRead8(kPowerAddress, kRegChargeCurrent, reg)) {
      status_.chargeCurrentMa = (reg & 0x7F) * 50;
    }
    if (i2cRead8(kPowerAddress, kRegSystemStatus, reg)) {
      status_.powerGood = (reg & 0x04) != 0;
      status_.chargeStatus = (reg & 0x18) >> 3;
    }
  }

  const PowerStatus &status() const {
    return status_;
  }

  const char *chargeStatusName() const {
    switch (status_.chargeStatus) {
      case 0:
        return "not charging";
      case 1:
        return "precharge";
      case 2:
        return "fast charge";
      case 3:
        return "done";
    }
    return "unknown";
  }

 private:
  static constexpr uint8_t kRegInputLimit = 0x00;
  static constexpr uint8_t kRegPowerOnConfig = 0x02;
  static constexpr uint8_t kRegChargeControl = 0x07;
  static constexpr uint8_t kRegSystemStatus = 0x0B;
  static constexpr uint8_t kRegBatteryVoltage = 0x0E;
  static constexpr uint8_t kRegSystemVoltage = 0x0F;
  static constexpr uint8_t kRegInputVoltage = 0x11;
  static constexpr uint8_t kRegChargeCurrent = 0x12;
  static constexpr uint8_t kRegDeviceId = 0x14;

  PowerStatus status_;

  bool initializeSy6970() {
    if (!i2cWrite8(kPowerAddress, kRegInputLimit, 0x08)) {
      return false;
    }
    if (!i2cWrite8(kPowerAddress, kRegPowerOnConfig, 0xDD)) {
      return false;
    }
    if (!i2cWrite8(kPowerAddress, kRegChargeControl, 0x8D)) {
      return false;
    }

    uint8_t reg = 0;
    if (!i2cRead8(kPowerAddress, kRegPowerOnConfig, reg)) {
      return false;
    }
    return i2cWrite8(kPowerAddress, kRegPowerOnConfig, reg | 0xC0);
  }
};

}  // namespace app
