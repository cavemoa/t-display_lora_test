#pragma once

#include <Arduino.h>
#include "config.h"
#include "packets.h"
#include "radio_service.h"

namespace app {

enum class LinkState : uint8_t {
  RadioError,
  Beaconing,
  NoSignal,
  OneWay,
  TwoWay,
  Stable,
  Weak,
  Lost,
};

enum class TestState : uint8_t {
  Idle,
  PendingProfileChange,
  RunningManual,
  RunningAdaptive,
  Passed,
  Failed,
  Recovering,
};

struct DeliveryWindow {
  uint32_t startMs = 0;
  uint32_t expected = 0;
  uint32_t received = 0;

  void begin(uint32_t now) {
    startMs = now;
    expected = 0;
    received = 0;
  }

  void add(uint32_t expectedDelta, bool receivedPacket) {
    expected += expectedDelta;
    if (receivedPacket) {
      ++received;
    }
  }

  uint16_t pdrPercent10() const {
    if (expected == 0) {
      return 0;
    }
    return static_cast<uint16_t>((received * 1000UL) / expected);
  }
};

struct AppState {
  uint32_t sequence = 0;
  uint32_t peerLastSeenMs = 0;
  uint16_t peerNodeId = 0;
  bool wasLinked = false;
  bool hasPeerSequence = false;
  uint32_t peerLastSequence = 0;
  uint32_t missedPackets = 0;
  uint32_t duplicatePackets = 0;
  uint32_t peerReceivedPackets = 0;
  uint32_t consecutiveMissedPackets = 0;
  uint32_t lastTxSequence = 0;
  uint32_t lastTxMs = 0;
  uint32_t lastAckSequence = 0;
  uint32_t lastRoundTripMs = 0;
  uint32_t lastTwoWaySuccessMs = 0;
  uint16_t testWindowSeconds = kDefaultTestSeconds;
  DeliveryWindow shortWindow;
  DeliveryWindow longWindow;
  TestState testState = TestState::Idle;
  uint8_t testProfileId = kDefaultProfileId;
  uint8_t recoveryProfileId = kRecoveryProfileId;
  uint8_t lastPassingProfileId = 0;
  uint8_t pendingProfileId = 0;
  uint32_t profileChangeDueMs = 0;
  uint32_t testStartedMs = 0;
  uint32_t testEndsMs = 0;
  uint32_t recoveryDueMs = 0;
  uint32_t testStartRxCount = 0;
  uint32_t testStartMissedPackets = 0;
  uint16_t testStartShortPdrPercent10 = 0;
  bool adaptiveEnabled = false;

  void begin() {
    const uint32_t now = millis();
    shortWindow.begin(now);
    longWindow.begin(now);
  }

  uint32_t nextSequence() {
    return ++sequence;
  }

  void noteTransmit(uint32_t packetSequence) {
    lastTxSequence = packetSequence;
    lastTxMs = millis();
  }

  void notePeerPacket(const Packet &packet) {
    const uint32_t now = millis();
    refreshWindows(now);

    peerNodeId = packet.sourceNode;
    peerLastSeenMs = now;

    uint32_t expectedDelta = 1;
    if (hasPeerSequence) {
      if (packet.sequence > peerLastSequence + 1) {
        const uint32_t missedDelta = packet.sequence - peerLastSequence - 1;
        missedPackets += missedDelta;
        consecutiveMissedPackets = missedDelta;
        expectedDelta += missedDelta;
      } else if (packet.sequence <= peerLastSequence) {
        ++duplicatePackets;
        expectedDelta = 0;
      } else {
        consecutiveMissedPackets = 0;
      }
    } else {
      hasPeerSequence = true;
      consecutiveMissedPackets = 0;
    }

    if (packet.sequence > peerLastSequence) {
      peerLastSequence = packet.sequence;
      ++peerReceivedPackets;
      shortWindow.add(expectedDelta, true);
      longWindow.add(expectedDelta, true);
    }
  }

  void noteAck(const Packet &packet) {
    lastAckSequence = packet.sequence;
    lastTwoWaySuccessMs = millis();
    if (packet.sequence == lastTxSequence && lastTxMs != 0) {
      lastRoundTripMs = millis() - lastTxMs;
    }
  }

  void noteAckSent() {
    lastTwoWaySuccessMs = millis();
  }

  uint32_t peerAgeMs() const {
    return peerLastSeenMs == 0 ? 0 : millis() - peerLastSeenMs;
  }

  uint32_t twoWayAgeMs() const {
    return lastTwoWaySuccessMs == 0 ? 0 : millis() - lastTwoWaySuccessMs;
  }

  uint16_t overallPdrPercent10() const {
    const uint32_t expected = peerReceivedPackets + missedPackets;
    if (expected == 0) {
      return 0;
    }
    return static_cast<uint16_t>((peerReceivedPackets * 1000UL) / expected);
  }

  void startManualTest(uint8_t profileId, uint16_t seconds) {
    startTest(profileId, seconds, false);
  }

  void startAdaptiveTest(uint8_t profileId, uint16_t seconds) {
    startTest(profileId, seconds, true);
  }

  void markProfileApplied(uint8_t profileId) {
    pendingProfileId = 0;
    testProfileId = profileId;
    testStartedMs = millis();
    testEndsMs = testStartedMs + (static_cast<uint32_t>(testWindowSeconds) * 1000UL);
    testStartRxCount = peerReceivedPackets;
    testStartMissedPackets = missedPackets;
    testStartShortPdrPercent10 = shortWindow.pdrPercent10();
    testState = adaptiveEnabled ? TestState::RunningAdaptive : TestState::RunningManual;
  }

  void markTestPassed() {
    lastPassingProfileId = testProfileId;
    testState = TestState::Passed;
  }

  void markTestFailed() {
    testState = TestState::Failed;
  }

  void startRecovery(uint8_t profileId) {
    recoveryProfileId = profileId;
    pendingProfileId = profileId;
    profileChangeDueMs = millis();
    recoveryDueMs = millis() + kProfileRecoveryMs;
    testState = TestState::Recovering;
  }

  void requestProfileRecovery(uint8_t profileId) {
    recoveryProfileId = profileId;
    pendingProfileId = profileId;
    profileChangeDueMs = millis();
    recoveryDueMs = millis() + kProfileRecoveryMs;
  }

  bool testRunning() const {
    return testState == TestState::PendingProfileChange ||
           testState == TestState::RunningManual ||
           testState == TestState::RunningAdaptive ||
           testState == TestState::Recovering;
  }

  bool testResultVisible() const {
    return testState == TestState::Passed || testState == TestState::Failed;
  }

  uint32_t testElapsedMs() const {
    if (testStartedMs == 0) {
      return 0;
    }
    return millis() - testStartedMs;
  }

  uint32_t testRemainingMs() const {
    if (testEndsMs == 0 || static_cast<int32_t>(testEndsMs - millis()) <= 0) {
      return 0;
    }
    return testEndsMs - millis();
  }

  bool testWindowElapsed() const {
    return testEndsMs != 0 && static_cast<int32_t>(millis() - testEndsMs) >= 0;
  }

  uint32_t currentTestReceivedPackets() const {
    if (peerReceivedPackets < testStartRxCount) {
      return 0;
    }
    return peerReceivedPackets - testStartRxCount;
  }

  uint32_t currentTestMissedPackets() const {
    if (missedPackets < testStartMissedPackets) {
      return 0;
    }
    return missedPackets - testStartMissedPackets;
  }

  uint16_t currentTestPdrPercent10() const {
    const uint32_t received = currentTestReceivedPackets();
    const uint32_t missed = currentTestMissedPackets();
    const uint32_t expected = received + missed;
    if (expected == 0) {
      return 0;
    }
    return static_cast<uint16_t>((received * 1000UL) / expected);
  }

  bool currentTestPassing() const {
    return lastTwoWaySuccessMs >= testStartedMs &&
           currentTestReceivedPackets() > 0 &&
           currentTestPdrPercent10() >= kStablePdrPercent10;
  }

  LinkState linkState(const RadioMetrics &metrics, Role role) const {
    if (!metrics.ready) {
      return LinkState::RadioError;
    }
    if (peerLastSeenMs == 0) {
      return role == Role::Entrance ? LinkState::Beaconing : LinkState::NoSignal;
    }
    if (millis() - peerLastSeenMs > kLinkLostMs) {
      return LinkState::Lost;
    }
    if (millis() - peerLastSeenMs > kLinkWarnMs) {
      return LinkState::Weak;
    }
    if (lastTwoWaySuccessMs == 0 || millis() - lastTwoWaySuccessMs > kLinkLostMs) {
      return LinkState::OneWay;
    }
    if (millis() - lastTwoWaySuccessMs <= kStableWindowMs &&
        shortWindow.pdrPercent10() >= kStablePdrPercent10 &&
        consecutiveMissedPackets == 0) {
      return LinkState::Stable;
    }
    return LinkState::TwoWay;
  }

  const char *linkStateName(const RadioMetrics &metrics, Role role) const {
    switch (linkState(metrics, role)) {
      case LinkState::RadioError:
        return "RADIO ERR";
      case LinkState::Beaconing:
        return "BEACON";
      case LinkState::NoSignal:
        return "NO SIGNAL";
      case LinkState::OneWay:
        return "ONE-WAY";
      case LinkState::TwoWay:
        return "TWO-WAY";
      case LinkState::Stable:
        return "STABLE";
      case LinkState::Weak:
        return "WEAK";
      case LinkState::Lost:
        return "LOST";
    }
    return "UNKNOWN";
  }

  const char *testStateName() const {
    switch (testState) {
      case TestState::Idle:
        return "IDLE";
      case TestState::PendingProfileChange:
        return "PENDING";
      case TestState::RunningManual:
        return "MANUAL";
      case TestState::RunningAdaptive:
        return "AUTO";
      case TestState::Passed:
        return "PASS";
      case TestState::Failed:
        return "FAIL";
      case TestState::Recovering:
        return "RECOVER";
    }
    return "UNKNOWN";
  }

 private:
  void refreshWindows(uint32_t now) {
    if (shortWindow.startMs == 0 || now - shortWindow.startMs >= kShortPdrWindowMs) {
      shortWindow.begin(now);
    }
    if (longWindow.startMs == 0 || now - longWindow.startMs >= kLongPdrWindowMs) {
      longWindow.begin(now);
    }
  }

  void startTest(uint8_t profileId, uint16_t seconds, bool adaptive) {
    adaptiveEnabled = adaptive;
    testWindowSeconds = seconds;
    testProfileId = profileId;
    pendingProfileId = profileId;
    profileChangeDueMs = millis() + kProfileChangeDelayMs;
    recoveryDueMs = millis() + kProfileRecoveryMs;
    testStartedMs = 0;
    testEndsMs = 0;
    testState = TestState::PendingProfileChange;
  }
};

}  // namespace app
