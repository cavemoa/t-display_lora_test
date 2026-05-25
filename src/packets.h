#pragma once

#include <Arduino.h>
#include "config.h"
#include "radio_profiles.h"

namespace app {

constexpr uint8_t kProtocolVersion = 1;
constexpr uint8_t kDefaultTtl = 1;
constexpr uint16_t kBroadcastNode = 0xFFFF;

enum class PacketType : uint8_t {
  Beacon = 1,
  Ack = 2,
  Probe = 3,
  ProfileSet = 4,
  ProfileResult = 5,
  Status = 6,
};

enum class TestWindowMode : uint8_t {
  Quick = 1,
  Balanced = 2,
  Confirm = 3,
};

struct Packet {
  uint8_t version;
  uint8_t packetType;
  uint16_t sourceNode;
  uint16_t destinationNode;
  uint32_t sequence;
  uint8_t ttl;
  uint8_t hopCount;
  uint8_t profileId;
  uint8_t role;
  int8_t txPowerDbm;
  int16_t rssiDbm10;
  int16_t snrDb10;
  uint32_t uptimeSeconds;
  uint16_t testWindowSeconds;
  uint16_t reserved;
};

static_assert(sizeof(Packet) <= 32, "Packet must stay compact for LoRa airtime");

inline uint16_t localNodeId() {
  const uint64_t mac = ESP.getEfuseMac();
  uint16_t node = static_cast<uint16_t>(mac & 0xFFFF);
  node ^= static_cast<uint16_t>((mac >> 16) & 0xFFFF);
  node ^= static_cast<uint16_t>((mac >> 32) & 0xFFFF);
  if (node == 0 || node == kBroadcastNode) {
    node ^= 0xA5A5;
  }
  return node;
}

inline uint16_t testWindowSecondsForMode(TestWindowMode mode) {
  switch (mode) {
    case TestWindowMode::Quick:
      return kQuickTestSeconds;
    case TestWindowMode::Balanced:
      return kDefaultTestSeconds;
    case TestWindowMode::Confirm:
      return kConfirmTestSeconds;
  }
  return kDefaultTestSeconds;
}

inline Packet makePacket(PacketType type,
                         uint16_t destination,
                         uint32_t sequence,
                         Role role,
                         const RadioProfile &profile,
                         uint16_t testWindowSeconds = kDefaultTestSeconds) {
  Packet packet = {};
  packet.version = kProtocolVersion;
  packet.packetType = static_cast<uint8_t>(type);
  packet.sourceNode = localNodeId();
  packet.destinationNode = destination;
  packet.sequence = sequence;
  packet.ttl = kDefaultTtl;
  packet.hopCount = 0;
  packet.profileId = profile.profileId;
  packet.role = static_cast<uint8_t>(role);
  packet.txPowerDbm = profile.txPowerDbm;
  packet.rssiDbm10 = 0;
  packet.snrDb10 = 0;
  packet.uptimeSeconds = millis() / 1000;
  packet.testWindowSeconds = testWindowSeconds;
  packet.reserved = 0;
  return packet;
}

inline bool isPacketForThisNode(const Packet &packet) {
  return packet.destinationNode == localNodeId() || packet.destinationNode == kBroadcastNode;
}

inline const char *packetTypeName(PacketType type) {
  switch (type) {
    case PacketType::Beacon:
      return "BEACON";
    case PacketType::Ack:
      return "ACK";
    case PacketType::Probe:
      return "PROBE";
    case PacketType::ProfileSet:
      return "PROFILE_SET";
    case PacketType::ProfileResult:
      return "PROFILE_RESULT";
    case PacketType::Status:
      return "STATUS";
  }
  return "UNKNOWN";
}

}  // namespace app
