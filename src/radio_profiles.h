#pragma once

#include <Arduino.h>
#include "config.h"

namespace app {

enum class Region : uint8_t {
  NzAu915 = 1,
};

struct RadioProfile {
  uint8_t profileId;
  uint16_t frequencyMhz10;
  uint16_t bandwidthKhz;
  uint8_t spreadingFactor;
  uint8_t codingRate;
  int8_t txPowerDbm;
  bool crcEnabled;
  const char *name;
};

constexpr uint8_t kDefaultProfileId = 1;
constexpr uint8_t kRecoveryProfileId = 1;

constexpr RadioProfile kRadioProfiles[] = {
    {1, 9150, 500, 9, 6, 20, true, "NZ915-SF9-P20"},
    {2, 9150, 500, 9, 6, 17, true, "NZ915-SF9-P17"},
    {3, 9150, 500, 9, 6, 14, true, "NZ915-SF9-P14"},
    {4, 9150, 500, 9, 6, 10, true, "NZ915-SF9-P10"},
    {5, 9150, 500, 7, 6, 20, true, "NZ915-SF7-P20"},
    {6, 9150, 500, 8, 6, 20, true, "NZ915-SF8-P20"},
    {7, 9150, 500, 10, 6, 20, true, "NZ915-SF10-P20"},
    {8, 9150, 500, 11, 6, 20, true, "NZ915-SF11-P20"},
    {9, 9150, 500, 12, 6, 20, true, "NZ915-SF12-P20"},
    {10, 9150, 500, 7, 6, 17, true, "NZ915-SF7-P17"},
    {11, 9150, 500, 7, 6, 14, true, "NZ915-SF7-P14"},
    {12, 9150, 500, 7, 6, 10, true, "NZ915-SF7-P10"},
};

constexpr size_t kRadioProfileCount = sizeof(kRadioProfiles) / sizeof(kRadioProfiles[0]);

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
        profile.bandwidthKhz == current.bandwidthKhz &&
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
        profile.bandwidthKhz == current.bandwidthKhz &&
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

}  // namespace app
