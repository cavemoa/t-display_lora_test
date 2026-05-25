#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include "config.h"
#include "radio_profiles.h"

namespace app {

class SettingsService {
 public:
  bool begin() {
    const bool opened = preferences_.begin("cave-lora", false);
    if (!opened) {
      return false;
    }

    roleOverrideEnabled_ = preferences_.getBool("role_ovr", false);
    role_ = roleOverrideEnabled_
                ? sanitizeRole(preferences_.getUChar("role", static_cast<uint8_t>(kRole)))
                : kRole;
    region_ = sanitizeRegion(preferences_.getUChar("region", static_cast<uint8_t>(Region::NzAu915)));
    profileId_ = preferences_.getUChar("profile", kDefaultProfileId);
    if (!isValidRadioProfileId(profileId_)) {
      profileId_ = kDefaultProfileId;
    }
    autoTestEnabled_ = preferences_.getBool("auto_test", false);
    hapticEnabled_ = preferences_.getBool("haptic", true);

    persistSanitizedValues();
    return true;
  }

  Role role() const {
    return role_;
  }

  const char *roleName() const {
    return role_ == Role::Entrance ? "ENTRANCE" : "MOBILE";
  }

  Region region() const {
    return region_;
  }

  const char *regionName() const {
    return "NZ/AU 915";
  }

  uint8_t profileId() const {
    return profileId_;
  }

  const RadioProfile &profile() const {
    return radioProfileById(profileId_);
  }

  bool autoTestEnabled() const {
    return autoTestEnabled_;
  }

  bool hapticEnabled() const {
    return hapticEnabled_;
  }

  bool roleOverrideEnabled() const {
    return roleOverrideEnabled_;
  }

  void setRole(Role role) {
    role_ = role;
    roleOverrideEnabled_ = true;
    preferences_.putUChar("role", static_cast<uint8_t>(role_));
    preferences_.putBool("role_ovr", roleOverrideEnabled_);
  }

  void setProfileId(uint8_t profileId) {
    setProfileId(profileId, true);
  }

  void setProfileId(uint8_t profileId, bool persist) {
    if (!isValidRadioProfileId(profileId)) {
      return;
    }
    profileId_ = profileId;
    if (persist) {
      preferences_.putUChar("profile", profileId_);
    }
  }

  void setAutoTestEnabled(bool enabled) {
    autoTestEnabled_ = enabled;
    preferences_.putBool("auto_test", autoTestEnabled_);
  }

  void setHapticEnabled(bool enabled) {
    hapticEnabled_ = enabled;
    preferences_.putBool("haptic", hapticEnabled_);
  }

 private:
  Preferences preferences_;
  Role role_ = kRole;
  Region region_ = Region::NzAu915;
  uint8_t profileId_ = kDefaultProfileId;
  bool autoTestEnabled_ = false;
  bool hapticEnabled_ = true;
  bool roleOverrideEnabled_ = false;

  Role sanitizeRole(uint8_t value) const {
    if (value == static_cast<uint8_t>(Role::Entrance)) {
      return Role::Entrance;
    }
    if (value == static_cast<uint8_t>(Role::Mobile)) {
      return Role::Mobile;
    }
    return kRole;
  }

  Region sanitizeRegion(uint8_t value) const {
    if (value == static_cast<uint8_t>(Region::NzAu915)) {
      return Region::NzAu915;
    }
    return Region::NzAu915;
  }

  void persistSanitizedValues() {
    preferences_.putUChar("role", static_cast<uint8_t>(role_));
    preferences_.putBool("role_ovr", roleOverrideEnabled_);
    preferences_.putUChar("region", static_cast<uint8_t>(region_));
    preferences_.putUChar("profile", profileId_);
    preferences_.putBool("auto_test", autoTestEnabled_);
    preferences_.putBool("haptic", hapticEnabled_);
  }
};

}  // namespace app
