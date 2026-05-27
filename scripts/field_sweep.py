#!/usr/bin/env python3
"""Run one-port field sweeps from whichever board is connected over USB."""

from __future__ import annotations

import argparse
import csv
from datetime import datetime
from pathlib import Path
import re
import sys
import time

import serial

from profile_timing import profile_result_settle_seconds

DEFAULT_PORT = "COM6"
DEFAULT_BAUD = 115200
DEFAULT_WINDOW_SECONDS = 30
DEFAULT_RECOVERY_PROFILE = 1
PEER_RESULT_RE = re.compile(r"\[test\] peer result=(PASS|FAIL) profile=(\d+)")
INTERESTING_TOKENS = (
    "bench_result",
    "[test]",
    "[profile]",
    "profile_selected",
    "profile_active",
    "[serial]",
    "bench,",
    "radio=ok",
    "radio=err",
)


def parse_profiles(value: str) -> list[int]:
    profiles: list[int] = []
    for part in value.split(","):
        token = part.strip()
        if not token:
            continue
        if "-" in token:
            start_text, end_text = token.split("-", 1)
            start = int(start_text)
            end = int(end_text)
            step = 1 if end >= start else -1
            profiles.extend(range(start, end + step, step))
        else:
            profiles.append(int(token))

    unique_profiles: list[int] = []
    for profile in profiles:
        if profile < 1:
            raise argparse.ArgumentTypeError("profile IDs must be positive")
        if profile not in unique_profiles:
            unique_profiles.append(profile)
    if not unique_profiles:
        raise argparse.ArgumentTypeError("at least one profile is required")
    return unique_profiles


def parse_kv_line(line: str) -> tuple[str, dict[str, str]]:
    parts = [part.strip() for part in line.split(",")]
    event = parts[0]
    values: dict[str, str] = {}
    for part in parts[1:]:
        if "=" not in part:
            continue
        key, value = part.split("=", 1)
        values[key.strip()] = value.strip()
    return event, values


def default_output_path() -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return Path("logs") / f"field_sweep_{stamp}.csv"


def send(ser: serial.Serial, command: str) -> None:
    ser.write((command.strip() + "\n").encode("utf-8"))
    ser.flush()


def read_lines(ser: serial.Serial) -> list[str]:
    lines: list[str] = []
    while ser.in_waiting:
        raw = ser.readline()
        if not raw:
            break
        text = raw.decode("utf-8", errors="replace").strip()
        if text:
            lines.append(text)
    return lines


def print_line(line: str) -> None:
    if any(token in line for token in INTERESTING_TOKENS):
        print(line)


def drain_lines(ser: serial.Serial, raw_log, label: str, duration_s: float) -> None:
    deadline = time.monotonic() + duration_s
    while time.monotonic() < deadline:
        for line in read_lines(ser):
            raw_log.write(f"{datetime.now().isoformat(timespec='milliseconds')},{label},{line}\n")
            print_line(line)
        time.sleep(0.02)


def force_local_recovery(ser: serial.Serial, raw_log, label: str, settle_seconds: float = 2.5) -> None:
    print(f"\n--- Force connected board to recovery profile {DEFAULT_RECOVERY_PROFILE} ---")
    for command in ("radio on", f"profile {DEFAULT_RECOVERY_PROFILE}", "profile apply", "profile"):
        send(ser, command)
        time.sleep(0.15)

    deadline = time.monotonic() + settle_seconds
    while time.monotonic() < deadline:
        for line in read_lines(ser):
            raw_log.write(f"{datetime.now().isoformat(timespec='milliseconds')},{label},{line}\n")
            print_line(line)
        time.sleep(0.02)


def run_profile(
    ser: serial.Serial,
    profile_id: int,
    run_index: int,
    repeat_count: int,
    window_seconds: int,
    timeout_seconds: int,
    raw_log,
    label: str,
    require_peer_result: bool,
) -> dict[str, str]:
    started_at = datetime.now()
    local_result: dict[str, str] = {}
    peer_result = ""

    print(f"\n=== Field profile {profile_id}, run {run_index}/{repeat_count}, {window_seconds}s ===")
    send(ser, f"profile {profile_id}")
    time.sleep(0.4)
    send(ser, f"test {window_seconds}")

    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        for line in read_lines(ser):
            raw_log.write(f"{datetime.now().isoformat(timespec='milliseconds')},{label},{line}\n")
            print_line(line)

            peer_match = PEER_RESULT_RE.search(line)
            if peer_match and int(peer_match.group(2)) == profile_id:
                peer_result = peer_match.group(1)

            event, values = parse_kv_line(line)
            try:
                result_profile_id = int(values.get("profile", "-1"))
            except ValueError:
                result_profile_id = -1
            if event in ("bench_result_pass", "bench_result_fail") and result_profile_id == profile_id:
                local_result = values

        if local_result and peer_result:
            break
        time.sleep(0.02)

    if local_result:
        drain_lines(ser, raw_log, label, profile_result_settle_seconds(profile_id))

    local_status = local_result.get("test", "")
    peer_confirmed = "yes" if peer_result else "no"
    if not local_status:
        overall = "INCOMPLETE"
    elif local_status == "FAIL" or peer_result == "FAIL":
        overall = "FAIL"
    elif local_status == "PASS" and peer_result == "PASS":
        overall = "PASS"
    elif local_status == "PASS" and not require_peer_result:
        overall = "PASS_OBSERVED"
    else:
        overall = "INCOMPLETE"

    row = {
        "started_at": started_at.isoformat(timespec="seconds"),
        "profile": str(profile_id),
        "run": str(run_index),
        "runs": str(repeat_count),
        "window_s": str(window_seconds),
        "overall": overall,
        "connected_result": local_status,
        "peer_result": peer_result,
        "peer_confirmed": peer_confirmed,
        "connected_pdr": local_result.get("pdr", ""),
        "connected_rssi": local_result.get("rssi", ""),
        "connected_snr": local_result.get("snr", ""),
        "connected_rx": local_result.get("rx", ""),
        "connected_missed": local_result.get("miss", ""),
        "connected_tx": local_result.get("tx", ""),
        "connected_rtt_ms": local_result.get("rtt", ""),
        "connected_node": local_result.get("node", ""),
        "peer_node": local_result.get("peer", ""),
    }
    print(
        "result: "
        f"{row['overall']} {label}={row['connected_result'] or 'missing'} "
        f"peer={row['peer_result'] or 'missing'} pdr={row['connected_pdr'] or '?'}"
    )
    return row


def print_summary(rows: list[dict[str, str]]) -> None:
    print("\nSUMMARY")
    for profile_id in sorted({int(row["profile"]) for row in rows}):
        profile_rows = [row for row in rows if int(row["profile"]) == profile_id]
        pass_count = sum(1 for row in profile_rows if row["overall"] in ("PASS", "PASS_OBSERVED"))
        peer_confirmed_count = sum(1 for row in profile_rows if row["peer_confirmed"] == "yes")
        pdr_values = [float(row["connected_pdr"]) for row in profile_rows if row["connected_pdr"]]
        avg_pdr = sum(pdr_values) / len(pdr_values) if pdr_values else 0.0
        print(
            f"profile {profile_id}: {pass_count}/{len(profile_rows)} pass, "
            f"peer_confirmed={peer_confirmed_count}/{len(profile_rows)}, "
            f"connected_avg_pdr={avg_pdr:.1f}%"
        )


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Run field tests from one connected board."
    )
    parser.add_argument("--port", default=DEFAULT_PORT, help="connected board serial port")
    parser.add_argument("--label", default="connected", help="label for the connected board in raw logs")
    parser.add_argument("--baud", type=int, default=DEFAULT_BAUD, help="serial baud rate")
    parser.add_argument("--profiles", type=parse_profiles, default=parse_profiles("1-12"))
    parser.add_argument("--window", type=int, default=DEFAULT_WINDOW_SECONDS, choices=(10, 30, 60))
    parser.add_argument("--repeat", type=int, default=1, help="number of runs per profile")
    parser.add_argument(
        "--require-peer-result",
        action="store_true",
        help="mark local PASS with missing peer result as incomplete instead of PASS_OBSERVED",
    )
    parser.add_argument("--no-warmup", action="store_true", help="skip the initial profile-1 warmup test")
    parser.add_argument("--timeout", type=int, default=0, help="per-profile timeout in seconds")
    parser.add_argument("--output", type=Path, default=default_output_path())
    parser.add_argument("--settle", type=float, default=2.0, help="seconds to drain startup logs first")
    args = parser.parse_args()

    if args.repeat < 1:
        parser.error("--repeat must be at least 1")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    raw_output = args.output.with_suffix(".log")
    timeout_seconds = args.timeout or args.window + 18
    fieldnames = [
        "started_at",
        "profile",
        "run",
        "runs",
        "window_s",
        "overall",
        "connected_result",
        "peer_result",
        "peer_confirmed",
        "connected_pdr",
        "connected_rssi",
        "connected_snr",
        "connected_rx",
        "connected_missed",
        "connected_tx",
        "connected_rtt_ms",
        "connected_node",
        "peer_node",
    ]

    rows: list[dict[str, str]] = []
    ser = serial.Serial(args.port, args.baud, timeout=0.05)
    ser.dtr = False
    ser.rts = False

    try:
        with raw_output.open("w", encoding="utf-8", newline="") as raw_log, args.output.open(
            "w", encoding="utf-8", newline=""
        ) as csv_file:
            writer = csv.DictWriter(csv_file, fieldnames=fieldnames)
            writer.writeheader()

            print(f"opened {args.label}={args.port} baud={args.baud}")
            print(f"csv log: {args.output}")
            print(f"raw log: {raw_output}")

            time.sleep(args.settle)
            for line in read_lines(ser):
                raw_log.write(f"{datetime.now().isoformat(timespec='milliseconds')},{args.label},{line}\n")

            send(ser, "status")
            force_local_recovery(ser, raw_log, args.label)

            if not args.no_warmup:
                warmup_window = 10 if args.window >= 10 else args.window
                print("\n--- Warmup sync test on recovery profile 1 ---")
                run_profile(
                    ser=ser,
                    profile_id=DEFAULT_RECOVERY_PROFILE,
                    run_index=1,
                    repeat_count=1,
                    window_seconds=warmup_window,
                    timeout_seconds=warmup_window + 18,
                    raw_log=raw_log,
                    label=args.label,
                    require_peer_result=args.require_peer_result,
                )
                force_local_recovery(ser, raw_log, args.label)

            for profile_id in args.profiles:
                for run_index in range(1, args.repeat + 1):
                    row = run_profile(
                        ser=ser,
                        profile_id=profile_id,
                        run_index=run_index,
                        repeat_count=args.repeat,
                        window_seconds=args.window,
                        timeout_seconds=timeout_seconds,
                        raw_log=raw_log,
                        label=args.label,
                        require_peer_result=args.require_peer_result,
                    )
                    rows.append(row)
                    writer.writerow(row)
                    csv_file.flush()
                    force_local_recovery(ser, raw_log, args.label)

            print_summary(rows)
            print("\nfield sweep complete")
        return 0
    finally:
        ser.close()


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except serial.SerialException as exc:
        print(f"serial error: {exc}", file=sys.stderr)
        raise SystemExit(2)
    except KeyboardInterrupt:
        print("\ninterrupted", file=sys.stderr)
        raise SystemExit(130)
