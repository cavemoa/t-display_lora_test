"""Profile timing helpers shared by the bench and field sweep scripts."""

from __future__ import annotations

import math


PREAMBLE_LENGTH = 16
CRC_ENABLED = True
CODING_RATE = 6
RESULT_REPEAT_COUNT = 3
PROFILE_RESULT_EXCHANGE_SECONDS = 3.5
PROFILE_RESULT_REPEAT_SECONDS = 0.8

PROFILE_CONFIG: dict[int, tuple[float, int]] = {
    1: (62.5, 9),
    2: (62.5, 9),
    3: (62.5, 9),
    4: (62.5, 9),
    5: (62.5, 7),
    6: (62.5, 8),
    7: (62.5, 10),
    8: (62.5, 11),
    9: (62.5, 12),
    10: (62.5, 7),
    11: (62.5, 7),
    12: (62.5, 7),
    13: (62.5, 8),
    14: (62.5, 8),
    15: (62.5, 8),
    16: (62.5, 10),
    17: (62.5, 10),
    18: (62.5, 10),
    19: (62.5, 11),
    20: (62.5, 11),
    21: (62.5, 11),
    22: (62.5, 12),
    23: (62.5, 12),
    24: (62.5, 12),
    25: (125.0, 9),
    26: (125.0, 9),
    27: (125.0, 9),
    28: (125.0, 9),
    29: (125.0, 7),
    30: (125.0, 12),
}


def profile_airtime_ms(profile_id: int, payload_bytes: int = 32) -> int:
    bandwidth_khz, spreading_factor = PROFILE_CONFIG.get(profile_id, PROFILE_CONFIG[1])
    symbol_ms = (1 << spreading_factor) / bandwidth_khz
    low_data_rate_optimize = 1 if symbol_ms >= 16.0 else 0
    crc = 1 if CRC_ENABLED else 0
    payload_bits = (8 * payload_bytes) - (4 * spreading_factor) + 28 + (16 * crc)
    denominator = 4 * (spreading_factor - (2 * low_data_rate_optimize))
    payload_symbol_groups = math.ceil(payload_bits / denominator)
    payload_symbols = 8 + (max(payload_symbol_groups, 0) * CODING_RATE)
    return math.ceil((PREAMBLE_LENGTH + 4.25 + payload_symbols) * symbol_ms)


def profile_packet_interval_ms(profile_id: int) -> int:
    airtime_ms = profile_airtime_ms(profile_id)
    guard_ms = max(300, airtime_ms // 4)
    return max(1000, airtime_ms + guard_ms)


def profile_result_settle_seconds(profile_id: int) -> float:
    repeat_seconds = max(PROFILE_RESULT_REPEAT_SECONDS, profile_packet_interval_ms(profile_id) / 1000.0)
    exchange_seconds = 0.52 + (repeat_seconds * RESULT_REPEAT_COUNT) + 0.5
    return max(PROFILE_RESULT_EXCHANGE_SECONDS, exchange_seconds) + 1.5
