#pragma once

#include <Arduino.h>
#include <math.h>
#include "config.h"

namespace app {

enum class Region : uint8_t {
  NzAu915 = 1,
};

struct RadioProfile {
  uint8_t profileId;
  uint16_t frequencyMhz10;
  float bandwidthKhz;
  uint8_t spreadingFactor;
  uint8_t codingRate;
  int8_t txPowerDbm;
  bool crcEnabled;
  const char *name;
};

constexpr uint8_t kDefaultProfileId = 1;
constexpr uint8_t kRecoveryProfileId = 1;

constexpr RadioProfile kRadioProfiles[] = {
    {1, 9150, 62.5F, 9, 6, 20, true, "NZ915-B62-SF9-P20"},
    {2, 9150, 62.5F, 9, 6, 17, true, "NZ915-B62-SF9-P17"},
    {3, 9150, 62.5F, 9, 6, 14, true, "NZ915-B62-SF9-P14"},
    {4, 9150, 62.5F, 9, 6, 10, true, "NZ915-B62-SF9-P10"},
    {5, 9150, 62.5F, 7, 6, 20, true, "NZ915-B62-SF7-P20"},
    {6, 9150, 62.5F, 8, 6, 20, true, "NZ915-B62-SF8-P20"},
    {7, 9150, 62.5F, 10, 6, 20, true, "NZ915-B62-SF10-P20"},
    {8, 9150, 62.5F, 11, 6, 20, true, "NZ915-B62-SF11-P20"},
    {9, 9150, 62.5F, 12, 6, 20, true, "NZ915-B62-SF12-P20"},
    {10, 9150, 62.5F, 7, 6, 17, true, "NZ915-B62-SF7-P17"},
    {11, 9150, 62.5F, 7, 6, 14, true, "NZ915-B62-SF7-P14"},
    {12, 9150, 62.5F, 7, 6, 10, true, "NZ915-B62-SF7-P10"},
    {13, 9150, 62.5F, 8, 6, 17, true, "NZ915-B62-SF8-P17"},
    {14, 9150, 62.5F, 8, 6, 14, true, "NZ915-B62-SF8-P14"},
    {15, 9150, 62.5F, 8, 6, 10, true, "NZ915-B62-SF8-P10"},
    {16, 9150, 62.5F, 10, 6, 17, true, "NZ915-B62-SF10-P17"},
    {17, 9150, 62.5F, 10, 6, 14, true, "NZ915-B62-SF10-P14"},
    {18, 9150, 62.5F, 10, 6, 10, true, "NZ915-B62-SF10-P10"},
    {19, 9150, 62.5F, 11, 6, 17, true, "NZ915-B62-SF11-P17"},
    {20, 9150, 62.5F, 11, 6, 14, true, "NZ915-B62-SF11-P14"},
    {21, 9150, 62.5F, 11, 6, 10, true, "NZ915-B62-SF11-P10"},
    {22, 9150, 62.5F, 12, 6, 17, true, "NZ915-B62-SF12-P17"},
    {23, 9150, 62.5F, 12, 6, 14, true, "NZ915-B62-SF12-P14"},
    {24, 9150, 62.5F, 12, 6, 10, true, "NZ915-B62-SF12-P10"},
    {25, 9150, 125.0F, 9, 6, 20, true, "NZ915-B125-SF9-P20"},
    {26, 9150, 125.0F, 9, 6, 17, true, "NZ915-B125-SF9-P17"},
    {27, 9150, 125.0F, 9, 6, 14, true, "NZ915-B125-SF9-P14"},
    {28, 9150, 125.0F, 9, 6, 10, true, "NZ915-B125-SF9-P10"},
    {29, 9150, 125.0F, 7, 6, 20, true, "NZ915-B125-SF7-P20"},
    {30, 9150, 125.0F, 12, 6, 20, true, "NZ915-B125-SF12-P20"},
};

constexpr size_t kRadioProfileCount = sizeof(kRadioProfiles) / sizeof(kRadioProfiles[0]);
constexpr uint8_t kRangeSweepProfileIds[] = {
    12, 11, 10, 5,
    15, 14, 13, 6,
    4, 3, 2, 1,
    18, 17, 16, 7,
    21, 20, 19, 8,
    24, 23, 22, 9,
};
constexpr size_t kRangeSweepProfileCount = sizeof(kRangeSweepProfileIds) / sizeof(kRangeSweepProfileIds[0]);

inline const RadioProfile &defaultRadioProfile() {
  return kRadioProfiles[0];
}

inline const RadioProfile &radioProfileById(uint8_t profileId) {
  for (const RadioProfile &profile : kRadioProfiles) {
    if (profile.profileId == profileId) {
      return profile;
    }
  }
  return defaultRadioProfile();
}

inline bool isValidRadioProfileId(uint8_t profileId) {
  for (const RadioProfile &profile : kRadioProfiles) {
    if (profile.profileId == profileId) {
      return true;
    }
  }
  return false;
}

inline bool sameBandwidth(float left, float right) {
  const float delta = left > right ? left - right : right - left;
  return delta < 0.01F;
}

inline uint8_t nextProfileId(uint8_t profileId) {
  for (size_t i = 0; i < kRadioProfileCount; ++i) {
    if (kRadioProfiles[i].profileId == profileId) {
      return kRadioProfiles[(i + 1) % kRadioProfileCount].profileId;
    }
  }
  return kDefaultProfileId;
}

inline uint8_t previousProfileId(uint8_t profileId) {
  for (size_t i = 0; i < kRadioProfileCount; ++i) {
    if (kRadioProfiles[i].profileId == profileId) {
      const size_t previous = i == 0 ? kRadioProfileCount - 1 : i - 1;
      return kRadioProfiles[previous].profileId;
    }
  }
  return kDefaultProfileId;
}

inline uint8_t nextLowerPowerProfileId(uint8_t profileId) {
  const RadioProfile &current = radioProfileById(profileId);
  uint8_t bestId = profileId;
  int8_t bestPower = -128;

  for (const RadioProfile &profile : kRadioProfiles) {
    if (profile.frequencyMhz10 == current.frequencyMhz10 &&
        sameBandwidth(profile.bandwidthKhz, current.bandwidthKhz) &&
        profile.spreadingFactor == current.spreadingFactor &&
        profile.codingRate == current.codingRate &&
        profile.txPowerDbm < current.txPowerDbm &&
        profile.txPowerDbm > bestPower) {
      bestPower = profile.txPowerDbm;
      bestId = profile.profileId;
    }
  }

  return bestId;
}

inline uint8_t nextLowerSfProfileId(uint8_t profileId) {
  const RadioProfile &current = radioProfileById(profileId);
  uint8_t bestId = profileId;
  uint8_t bestSf = 0;

  for (const RadioProfile &profile : kRadioProfiles) {
    if (profile.frequencyMhz10 == current.frequencyMhz10 &&
        sameBandwidth(profile.bandwidthKhz, current.bandwidthKhz) &&
        profile.codingRate == current.codingRate &&
        profile.txPowerDbm == current.txPowerDbm &&
        profile.spreadingFactor < current.spreadingFactor &&
        profile.spreadingFactor > bestSf) {
      bestSf = profile.spreadingFactor;
      bestId = profile.profileId;
    }
  }

  return bestId;
}

inline float profileFrequencyMhz(const RadioProfile &profile) {
  return profile.frequencyMhz10 / 10.0F;
}

inline uint32_t profileAirtimeMs(const RadioProfile &profile, uint8_t payloadBytes = 32) {
  const float symbolMs = (static_cast<float>(1UL << profile.spreadingFactor)) / profile.bandwidthKhz;
  const uint8_t lowDataRateOptimize = symbolMs >= 16.0F ? 1 : 0;
  const uint8_t implicitHeader = 0;
  const uint8_t crc = profile.crcEnabled ? 1 : 0;
  const int16_t payloadBits = static_cast<int16_t>(8 * payloadBytes) -
                              static_cast<int16_t>(4 * profile.spreadingFactor) +
                              28 + (16 * crc) - (20 * implicitHeader);
  const int16_t denominator = 4 * (profile.spreadingFactor - (2 * lowDataRateOptimize));
  const float payloadSymbolGroups = ceilf(static_cast<float>(payloadBits) / denominator);
  const float payloadSymbols = 8.0F + ((payloadSymbolGroups > 0.0F ? payloadSymbolGroups : 0.0F) *
                                      profile.codingRate);
  const float totalMs = (kRadioPreambleLength + 4.25F + payloadSymbols) * symbolMs;
  return static_cast<uint32_t>(ceilf(totalMs));
}

inline uint32_t profilePacketIntervalMs(const RadioProfile &profile) {
  const uint32_t airtimeMs = profileAirtimeMs(profile);
  const uint32_t airtimeGuardMs = airtimeMs / 4UL;
  const uint32_t guardMs = airtimeGuardMs > 300UL ? airtimeGuardMs : 300UL;
  const uint32_t intervalMs = airtimeMs + guardMs;
  return intervalMs > 1000UL ? intervalMs : 1000UL;
}

}  // namespace app
