#pragma once

#include <Arduino.h>
#include <RadioLib.h>
#include <SPI.h>
#include "config.h"
#include "packets.h"
#include "radio_profiles.h"

namespace app {

struct RadioMetrics {
  bool ready = false;
  int16_t lastError = RADIOLIB_ERR_NONE;
  int16_t lastRssiDbm10 = 0;
  int16_t lastSnrDb10 = 0;
  uint32_t txCount = 0;
  uint32_t rxCount = 0;
  uint32_t lastRxMs = 0;
  uint32_t lastSeq = 0;
};

class RadioService {
 public:
  RadioService();

  void preparePins();
  bool preflight(uint32_t busyTimeoutMs);
  bool begin(const RadioProfile &profile);
  bool applyProfile(const RadioProfile &profile);
  bool send(Packet packet);
  bool receive(Packet &packet);

  const RadioMetrics &metrics() const {
    return metrics_;
  }

  const RadioProfile &activeProfile() const {
    return activeProfile_;
  }

 private:
  SPIClass spi_;
  LR1121 radio_;
  RadioMetrics metrics_;
  RadioProfile activeProfile_ = defaultRadioProfile();
  bool receiving_ = false;

  bool configure(const RadioProfile &profile);
  bool startReceiveMode();
};

}  // namespace app
