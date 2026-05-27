#include "radio_service.h"

namespace app {

namespace {
static const uint32_t kRfSwitchDioPins[] = {
    RADIOLIB_LR11X0_DIO5,
    RADIOLIB_LR11X0_DIO6,
    RADIOLIB_NC,
    RADIOLIB_NC,
    RADIOLIB_NC,
};

static const Module::RfSwitchMode_t kRfSwitchTable[] = {
    {LR11x0::MODE_STBY, {LOW, LOW}},
    {LR11x0::MODE_RX, {HIGH, LOW}},
    {LR11x0::MODE_TX, {LOW, HIGH}},
    {LR11x0::MODE_TX_HP, {LOW, HIGH}},
    {LR11x0::MODE_TX_HF, {LOW, LOW}},
    {LR11x0::MODE_GNSS, {LOW, LOW}},
    {LR11x0::MODE_WIFI, {LOW, LOW}},
    END_OF_MODE_TABLE,
};
}  // namespace

RadioService::RadioService()
    : spi_(HSPI), radio_(new Module(kRadioCsPin, kRadioIrqPin, kRadioRstPin, kRadioBusyPin, spi_)) {}

void RadioService::preparePins() {
  pinMode(kRadioCsPin, OUTPUT);
  digitalWrite(kRadioCsPin, HIGH);
  pinMode(kRadioRstPin, OUTPUT);
  digitalWrite(kRadioRstPin, HIGH);
  pinMode(kRadioBusyPin, INPUT);
  pinMode(kRadioIrqPin, INPUT);
}

bool RadioService::preflight(uint32_t busyTimeoutMs) {
  spi_.begin(kRadioSclkPin, kRadioMisoPin, kRadioMosiPin, kRadioCsPin);
  preparePins();

  digitalWrite(kRadioRstPin, LOW);
  delay(10);
  digitalWrite(kRadioRstPin, HIGH);
  delay(300);

  const uint32_t startMs = millis();
  while (digitalRead(kRadioBusyPin) == HIGH) {
    if (millis() - startMs >= busyTimeoutMs) {
      metrics_.lastError = RADIOLIB_ERR_SPI_CMD_TIMEOUT;
      metrics_.ready = false;
      Serial.printf("[radio] preflight busy timeout pin=%u timeout=%lums\n",
                    kRadioBusyPin,
                    static_cast<unsigned long>(busyTimeoutMs));
      return false;
    }
    delay(1);
  }

  Serial.println("[radio] preflight ok");
  return true;
}

bool RadioService::begin(const RadioProfile &profile) {
  spi_.begin(kRadioSclkPin, kRadioMisoPin, kRadioMosiPin, kRadioCsPin);
  receiving_ = false;

  Serial.println("[radio] LR1121 init");
  metrics_.lastError = radio_.begin(kRadioFrequencyMhz,
                                    kRadioBandwidthKhz,
                                    kRadioSpreadingFactor,
                                    kRadioCodingRate,
                                    kRadioSyncWord,
                                    kRadioTxPowerDbm,
                                    kRadioPreambleLength,
                                    kRadioTcxoVoltage);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] begin failed: %d\n", metrics_.lastError);
    metrics_.ready = false;
    return false;
  }

  radio_.setRfSwitchTable(kRfSwitchDioPins, kRfSwitchTable);
  Serial.println("[radio] rf_switch dio5/dio6 tx=0/1 rx=1/0");

  metrics_.lastError = radio_.setTCXO(kRadioTcxoVoltage);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setTCXO failed: %d\n", metrics_.lastError);
    metrics_.ready = false;
    return false;
  }
  Serial.printf("[radio] tcxo %.1f V\n", kRadioTcxoVoltage);

  if (!configure(profile)) {
    metrics_.ready = false;
    return false;
  }

  metrics_.ready = true;
  if (kRadioRxEnabled && !startReceiveMode()) {
    metrics_.ready = false;
    return false;
  }

  Serial.println("[radio] ready");
  return true;
}

bool RadioService::applyProfile(const RadioProfile &profile) {
  if (!metrics_.ready) {
    return false;
  }

  radio_.standby();
  if (!configure(profile)) {
    metrics_.ready = false;
    return false;
  }

  metrics_.ready = true;
  if (!kRadioRxEnabled) {
    receiving_ = false;
    return true;
  }
  return startReceiveMode();
}

bool RadioService::configure(const RadioProfile &profile) {
  activeProfile_ = profile;

  metrics_.lastError = radio_.setFrequency(profileFrequencyMhz(profile));
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setFrequency failed: %d\n", metrics_.lastError);
    return false;
  }

  metrics_.lastError = radio_.setBandwidth(profile.bandwidthKhz);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setBandwidth failed: %d\n", metrics_.lastError);
    return false;
  }

  metrics_.lastError = radio_.setSpreadingFactor(profile.spreadingFactor);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setSpreadingFactor failed: %d\n", metrics_.lastError);
    return false;
  }

  metrics_.lastError = radio_.setCodingRate(profile.codingRate);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setCodingRate failed: %d\n", metrics_.lastError);
    return false;
  }

  metrics_.lastError = radio_.setSyncWord(kRadioSyncWord);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setSyncWord failed: %d\n", metrics_.lastError);
    return false;
  }

  int8_t txPowerDbm = profile.txPowerDbm;
  if (txPowerDbm > kRadioMaxTxPowerDbm) {
    Serial.printf("[radio] TX power clamped from %d dBm to %d dBm\n",
                  txPowerDbm,
                  kRadioMaxTxPowerDbm);
    txPowerDbm = kRadioMaxTxPowerDbm;
  }

  metrics_.lastError = radio_.setOutputPower(txPowerDbm, kRadioForceHighPowerPa);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setOutputPower failed: %d\n", metrics_.lastError);
    return false;
  }

  metrics_.lastError = radio_.setRxBoostedGainMode(kRadioRxBoosted);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setRxBoostedGainMode failed: %d\n", metrics_.lastError);
    return false;
  }

  metrics_.lastError = radio_.setPreambleLength(kRadioPreambleLength);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setPreambleLength failed: %d\n", metrics_.lastError);
    return false;
  }

  metrics_.lastError = radio_.setCRC(profile.crcEnabled);
  if (metrics_.lastError != RADIOLIB_ERR_NONE) {
    Serial.printf("[radio] setCRC failed: %d\n", metrics_.lastError);
    return false;
  }

  Serial.printf("[radio] profile #%u %s %.1f MHz BW %.1f kHz SF%u CR%u tx %d dBm PA %s RX %s CRC %s\n",
                profile.profileId,
                profile.name,
                profileFrequencyMhz(profile),
                profile.bandwidthKhz,
                profile.spreadingFactor,
                profile.codingRate,
                txPowerDbm,
                kRadioForceHighPowerPa ? "HP" : "AUTO",
                kRadioRxBoosted ? "boost" : "normal",
                profile.crcEnabled ? "on" : "off");
  return true;
}

bool RadioService::send(Packet packet) {
  if (!metrics_.ready) {
    return false;
  }

  receiving_ = false;
  metrics_.lastError = radio_.transmit(reinterpret_cast<uint8_t *>(&packet), sizeof(packet));
  if (metrics_.lastError == RADIOLIB_ERR_NONE) {
    ++metrics_.txCount;
    if (kRadioRxEnabled) {
      startReceiveMode();
    }
    return true;
  }

  Serial.printf("[radio] transmit failed: %d\n", metrics_.lastError);
  if (kRadioRxEnabled) {
    startReceiveMode();
  }
  return false;
}

bool RadioService::receive(Packet &packet) {
  if (!metrics_.ready) {
    return false;
  }
  if (!kRadioRxEnabled) {
    return false;
  }

  if (!receiving_) {
    startReceiveMode();
    return false;
  }

  if (digitalRead(kRadioIrqPin) == LOW) {
    return false;
  }

  receiving_ = false;
  metrics_.lastError = radio_.readData(reinterpret_cast<uint8_t *>(&packet), sizeof(packet));
  if (metrics_.lastError == RADIOLIB_ERR_NONE) {
    metrics_.lastRssiDbm10 = static_cast<int16_t>(radio_.getRSSI() * 10.0F);
    metrics_.lastSnrDb10 = static_cast<int16_t>(radio_.getSNR() * 10.0F);
    metrics_.lastRxMs = millis();
    metrics_.lastSeq = packet.sequence;
    ++metrics_.rxCount;
    startReceiveMode();
    return true;
  }

  if (metrics_.lastError != RADIOLIB_ERR_CRC_MISMATCH &&
      metrics_.lastError != RADIOLIB_ERR_SPI_CMD_FAILED) {
    Serial.printf("[radio] read failed: %d\n", metrics_.lastError);
  }

  startReceiveMode();
  return false;
}

bool RadioService::startReceiveMode() {
  if (!metrics_.ready) {
    receiving_ = false;
    return false;
  }

  metrics_.lastError = radio_.startReceive();
  if (metrics_.lastError == RADIOLIB_ERR_NONE) {
    receiving_ = true;
    return true;
  }

  receiving_ = false;
  Serial.printf("[radio] startReceive failed: %d\n", metrics_.lastError);
  return false;
}

}  // namespace app
