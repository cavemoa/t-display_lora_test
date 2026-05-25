#pragma once

#include <Arduino.h>
#include <Wire.h>
#include "config.h"
#include "i2c_helpers.h"

namespace app {

struct DebouncedButton {
  uint8_t pin = 0;
  bool lastPressed = false;
  bool stablePressed = false;
  bool edgePressed = false;
  uint16_t pressCount = 0;
  uint32_t lastChangeMs = 0;

  void begin(uint8_t inputPin) {
    pin = inputPin;
    pinMode(pin, INPUT_PULLUP);
    const bool pressed = digitalRead(pin) == LOW;
    lastPressed = pressed;
    stablePressed = pressed;
    edgePressed = false;
    pressCount = 0;
    lastChangeMs = millis();
  }

  void update(uint32_t now) {
    edgePressed = false;
    const bool pressed = digitalRead(pin) == LOW;
    if (pressed != lastPressed) {
      lastChangeMs = now;
      lastPressed = pressed;
    }

    if (now - lastChangeMs < kDebounceMs) {
      return;
    }

    if (pressed && !stablePressed) {
      edgePressed = true;
      ++pressCount;
    }
    stablePressed = pressed;
  }

  bool rawHigh() const {
    return digitalRead(pin) == HIGH;
  }

  static constexpr uint32_t kDebounceMs = 40;
};

struct TouchPoint {
  bool touched = false;
  uint8_t fingers = 0;
  uint16_t x = 0;
  uint16_t y = 0;
  uint8_t pressure = 0;
};

class InputService {
 public:
  void begin() {
    startStopButton_.begin(kBootButtonPin);
    previousButton_.begin(kScreenPreviousButtonPin);
    nextButton_.begin(kScreenNextButtonPin);
    pinMode(kTouchInterruptPin, INPUT_PULLUP);

    Wire.begin(kI2cSdaPin, kI2cSclPin);
    resetTouch();
    touchReady_ = readTouchId(touchId_);
  }

  void update() {
    const uint32_t now = millis();
    startStopButton_.update(now);
    previousButton_.update(now);
    nextButton_.update(now);

    readTouch(touch_);
  }

  bool startStopPressed() const {
    return startStopButton_.edgePressed;
  }

  bool previousScreenPressed() const {
    return previousButton_.edgePressed;
  }

  bool nextScreenPressed() const {
    return nextButton_.edgePressed;
  }

  bool startStopRawHigh() const {
    return startStopButton_.rawHigh();
  }

  bool previousRawHigh() const {
    return previousButton_.rawHigh();
  }

  bool nextRawHigh() const {
    return nextButton_.rawHigh();
  }

  uint16_t startStopPressCount() const {
    return startStopButton_.pressCount;
  }

  uint16_t previousPressCount() const {
    return previousButton_.pressCount;
  }

  uint16_t nextPressCount() const {
    return nextButton_.pressCount;
  }

  bool touchReady() const {
    return touchReady_;
  }

  uint8_t touchId() const {
    return touchId_;
  }

  const TouchPoint &touch() const {
    return touch_;
  }

 private:
  static constexpr uint8_t kTouchFingerReg = 0x05;
  static constexpr uint8_t kTouchXHighReg = 0x01;
  static constexpr uint8_t kTouchYHighReg = 0x02;
  static constexpr uint8_t kTouchXyLowReg = 0x03;
  static constexpr uint8_t kTouchPressureReg = 0x04;
  static constexpr uint8_t kTouchIdReg = 0x06;

  DebouncedButton startStopButton_;
  DebouncedButton previousButton_;
  DebouncedButton nextButton_;
  bool touchReady_ = false;
  uint8_t touchId_ = 0;
  TouchPoint touch_;

  void resetTouch() {
    pinMode(kTouchResetPin, OUTPUT);
    digitalWrite(kTouchResetPin, HIGH);
    delay(100);
    digitalWrite(kTouchResetPin, LOW);
    delay(10);
    digitalWrite(kTouchResetPin, HIGH);
    delay(200);
  }

  bool readTouchId(uint8_t &id) {
    return i2cRead8(kTouchAddress, kTouchIdReg, id);
  }

  void readTouch(TouchPoint &point) {
    point = {};

    if (!touchReady_) {
      return;
    }

    uint8_t fingers = 0;
    if (!i2cRead8(kTouchAddress, kTouchFingerReg, fingers)) {
      return;
    }

    point.fingers = fingers & 0x0F;
    point.touched = point.fingers > 0;
    if (!point.touched) {
      return;
    }

    uint8_t xHigh = 0;
    uint8_t yHigh = 0;
    uint8_t xyLow = 0;
    uint8_t pressure = 0;
    if (!i2cRead8(kTouchAddress, kTouchXHighReg, xHigh) ||
        !i2cRead8(kTouchAddress, kTouchYHighReg, yHigh) ||
        !i2cRead8(kTouchAddress, kTouchXyLowReg, xyLow)) {
      point = {};
      return;
    }

    i2cRead8(kTouchAddress, kTouchPressureReg, pressure);
    point.x = (static_cast<uint16_t>(xHigh) << 4) | ((xyLow & 0xF0) >> 4);
    point.y = (static_cast<uint16_t>(yHigh) << 4) | (xyLow & 0x0F);
    point.pressure = pressure;
  }
};

}  // namespace app
