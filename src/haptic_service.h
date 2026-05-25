#pragma once

#include <Arduino.h>
#include "config.h"

namespace app {

class HapticService {
 public:
  void begin() {
    pinMode(kHapticPowerEnablePin, OUTPUT);
    digitalWrite(kHapticPowerEnablePin, HIGH);

    ledcSetup(kHapticPwmChannel, kHapticPwmFrequency, kHapticPwmResolution);
    ledcAttachPin(kHapticMotorPin, kHapticPwmChannel);
    ledcWrite(kHapticPwmChannel, 0);
  }

  void buzz(uint8_t duty, uint16_t durationMs) {
    duty_ = duty;
    stopAtMs_ = millis() + durationMs;
    ledcWrite(kHapticPwmChannel, duty_);
  }

  void update() {
    if (duty_ > 0 && static_cast<int32_t>(millis() - stopAtMs_) >= 0) {
      duty_ = 0;
      ledcWrite(kHapticPwmChannel, 0);
    }
  }

 private:
  uint8_t duty_ = 0;
  uint32_t stopAtMs_ = 0;
};

}  // namespace app
