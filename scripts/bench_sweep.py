#!/usr/bin/env python3
"""Run serial-triggered LoRa profile sweeps across two attached boards."""

from __future__ import annotations

import argparse
import csv
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path
import sys
import time

import serial

from profile_timing import profile_result_settle_seconds


DEFAULT_BAUD = 115200
DEFAULT_ENTRANCE_PORT = "COM6"
DEFAULT_MOBILE_PORT = "COM7"
DEFAULT_WINDOW_SECONDS = 10
DEFAULT_RECOVERY_PROFILE = 1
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


@dataclass
class Board:
    name: str
    port_name: str
    serial_port: serial.Serial

    def send(self, command: str) -> None:
        self.serial_port.write((command.strip() + "\n").encode("utf-8"))
        self.serial_port.flush()

    def read_lines(self) -> list[str]:
        lines: list[str] = []
        while self.serial_port.in_waiting:
            raw = self.serial_port.readline()
            if not raw:
                break
            text = raw.decode("utf-8", errors="replace").strip()
            if text:
                lines.append(text)
        return lines

    def close(self) -> None:
        self.serial_port.close()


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


def float_or_blank(value: str | None) -> str:
    if value is None:
        return ""
    try:
        return f"{float(value):.1f}"
    except ValueError:
        return value


def int_or_blank(value: str | None) -> str:
    if value is None:
        return ""
    text = value.removesuffix("ms").removesuffix("s")
    try:
        return str(int(float(text)))
    except ValueError:
        return value


def default_output_path() -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return Path("logs") / f"bench_sweep_{stamp}.csv"


def open_board(name: str, port_name: str, baud: int) -> Board:
    ser = serial.Serial(port_name, baud, timeout=0.05)
    ser.dtr = False
    ser.rts = False
    return Board(name=name, port_name=port_name, serial_port=ser)


def drain_boards(boards: list[Board], raw_log, duration_s: float) -> None:
    deadline = time.monotonic() + duration_s
    while time.monotonic() < deadline:
        for board in boards:
            for line in board.read_lines():
                raw_log.write(f"{datetime.now().isoformat(timespec='milliseconds')},{board.name},{line}\n")
        time.sleep(0.02)


def print_line(board_name: str, line: str) -> None:
    if any(token in line for token in INTERESTING_TOKENS):
        print(f"{board_name}: {line}")


def force_recovery_profile(
    boards: list[Board],
    recovery_profile: int,
    raw_log,
    settle_seconds: float = 2.5,
) -> None:
    print(f"\n--- Force active recovery profile {recovery_profile} ---")
    for board in boards:
        board.send("radio on")
    time.sleep(0.2)
    for board in boards:
        board.send(f"profile {recovery_profile}")
        time.sleep(0.1)
        board.send("profile apply")
        time.sleep(0.1)
        board.send("profile")

    deadline = time.monotonic() + settle_seconds
    while time.monotonic() < deadline:
        for board in boards:
            for line in board.read_lines():
                raw_log.write(f"{datetime.now().isoformat(timespec='milliseconds')},{board.name},{line}\n")
                print_line(board.name, line)
        time.sleep(0.02)


def summarize_result(
    profile_id: int,
    run_index: int,
    repeat_count: int,
    window_seconds: int,
    started_at: datetime,
    result_by_role: dict[str, dict[str, str]],
) -> dict[str, str]:
    mobile = result_by_role.get("MOBILE", {})
    entrance = result_by_role.get("ENTRANCE", {})
    mobile_result = mobile.get("test", "")
    entrance_result = entrance.get("test", "")
    overall = "PASS" if mobile_result == "PASS" and entrance_result == "PASS" else "FAIL"
    if not mobile_result or not entrance_result:
        overall = "INCOMPLETE"

    return {
        "started_at": started_at.isoformat(timespec="seconds"),
        "profile": str(profile_id),
        "run": str(run_index),
        "runs": str(repeat_count),
        "window_s": str(window_seconds),
        "overall": overall,
        "mobile_result": mobile_result,
        "mobile_pdr": float_or_blank(mobile.get("pdr")),
        "mobile_rssi": float_or_blank(mobile.get("rssi")),
        "mobile_snr": float_or_blank(mobile.get("snr")),
        "mobile_rx": int_or_blank(mobile.get("rx")),
        "mobile_missed": int_or_blank(mobile.get("miss")),
        "mobile_tx": int_or_blank(mobile.get("tx")),
        "entrance_result": entrance_result,
        "entrance_pdr": float_or_blank(entrance.get("pdr")),
        "entrance_rssi": float_or_blank(entrance.get("rssi")),
        "entrance_snr": float_or_blank(entrance.get("snr")),
        "entrance_rx": int_or_blank(entrance.get("rx")),
        "entrance_missed": int_or_blank(entrance.get("miss")),
        "entrance_tx": int_or_blank(entrance.get("tx")),
        "entrance_rtt_ms": int_or_blank(entrance.get("rtt")),
        "mobile_node": mobile.get("node", ""),
        "entrance_node": entrance.get("node", ""),
    }


def run_profile(
    boards: list[Board],
    mobile: Board,
    profile_id: int,
    run_index: int,
    repeat_count: int,
    window_seconds: int,
    timeout_seconds: int,
    raw_log,
) -> dict[str, str]:
    started_at = datetime.now()
    result_by_role: dict[str, dict[str, str]] = {}

    print(f"\n=== Profile {profile_id}, run {run_index}/{repeat_count}, {window_seconds}s ===")
    mobile.send(f"profile {profile_id}")
    time.sleep(0.4)
    mobile.send(f"test {window_seconds}")

    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        for board in boards:
            for line in board.read_lines():
                raw_log.write(f"{datetime.now().isoformat(timespec='milliseconds')},{board.name},{line}\n")
                print_line(board.name, line)
                event, values = parse_kv_line(line)
                if event not in ("bench_result_pass", "bench_result_fail"):
                    continue
                role = values.get("role", board.name.upper())
                result_by_role[role] = values

        if "MOBILE" in result_by_role and "ENTRANCE" in result_by_role:
            break
        time.sleep(0.02)

    row = summarize_result(profile_id, run_index, repeat_count, window_seconds, started_at, result_by_role)
    print(
        "result: "
        f"{row['overall']} "
        f"mobile={row['mobile_result'] or 'missing'} pdr={row['mobile_pdr'] or '?'} "
        f"entrance={row['entrance_result'] or 'missing'} pdr={row['entrance_pdr'] or '?'}"
    )
    return row


def print_summary(rows: list[dict[str, str]]) -> None:
    profiles = sorted({int(row["profile"]) for row in rows})
    print("\nSUMMARY")
    for profile_id in profiles:
        profile_rows = [row for row in rows if int(row["profile"]) == profile_id]
        pass_count = sum(1 for row in profile_rows if row["overall"] == "PASS")
        complete_count = sum(1 for row in profile_rows if row["overall"] != "INCOMPLETE")
        mobile_pdrs = [float(row["mobile_pdr"]) for row in profile_rows if row["mobile_pdr"]]
        entrance_pdrs = [float(row["entrance_pdr"]) for row in profile_rows if row["entrance_pdr"]]
        mobile_avg = sum(mobile_pdrs) / len(mobile_pdrs) if mobile_pdrs else 0.0
        entrance_avg = sum(entrance_pdrs) / len(entrance_pdrs) if entrance_pdrs else 0.0
        print(
            f"profile {profile_id}: {pass_count}/{len(profile_rows)} pass "
            f"({complete_count} complete), "
            f"avg_pdr mobile={mobile_avg:.1f}% entrance={entrance_avg:.1f}%"
        )


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Sweep LoRa profiles by driving the mobile board over USB serial."
    )
    parser.add_argument("--entrance", default=DEFAULT_ENTRANCE_PORT, help="entrance board serial port")
    parser.add_argument("--mobile", default=DEFAULT_MOBILE_PORT, help="mobile board serial port")
    parser.add_argument("--baud", type=int, default=DEFAULT_BAUD, help="serial baud rate")
    parser.add_argument(
        "--profiles",
        type=parse_profiles,
        default=parse_profiles("2-4"),
        help="profile list/range, for example 2-4 or 2,3,4,10",
    )
    parser.add_argument("--window", type=int, default=DEFAULT_WINDOW_SECONDS, choices=(10, 30, 60))
    parser.add_argument("--repeat", type=int, default=1, help="number of runs per profile")
    parser.add_argument("--timeout", type=int, default=0, help="per-profile timeout in seconds")
    parser.add_argument("--output", type=Path, default=default_output_path())
    parser.add_argument("--settle", type=float, default=2.0, help="seconds to drain startup logs first")
    args = parser.parse_args()

    args.output.parent.mkdir(parents=True, exist_ok=True)
    raw_output = args.output.with_suffix(".log")
    timeout_seconds = args.timeout or args.window + 18
    if args.repeat < 1:
        parser.error("--repeat must be at least 1")

    fieldnames = [
        "started_at",
        "profile",
        "run",
        "runs",
        "window_s",
        "overall",
        "mobile_result",
        "mobile_pdr",
        "mobile_rssi",
        "mobile_snr",
        "mobile_rx",
        "mobile_missed",
        "mobile_tx",
        "entrance_result",
        "entrance_pdr",
        "entrance_rssi",
        "entrance_snr",
        "entrance_rx",
        "entrance_missed",
        "entrance_tx",
        "entrance_rtt_ms",
        "mobile_node",
        "entrance_node",
    ]

    entrance = open_board("entrance", args.entrance, args.baud)
    mobile = open_board("mobile", args.mobile, args.baud)
    boards = [entrance, mobile]
    rows: list[dict[str, str]] = []

    try:
        with raw_output.open("w", encoding="utf-8", newline="") as raw_log, args.output.open(
            "w", encoding="utf-8", newline=""
        ) as csv_file:
            writer = csv.DictWriter(csv_file, fieldnames=fieldnames)
            writer.writeheader()

            print(f"opened entrance={args.entrance} mobile={args.mobile} baud={args.baud}")
            print(f"csv log: {args.output}")
            print(f"raw log: {raw_output}")
            drain_boards(boards, raw_log, args.settle)

            entrance.send("status")
            mobile.send("status")
            force_recovery_profile(boards, DEFAULT_RECOVERY_PROFILE, raw_log)

            for profile_id in args.profiles:
                for run_index in range(1, args.repeat + 1):
                    row = run_profile(
                        boards=boards,
                        mobile=mobile,
                        profile_id=profile_id,
                        run_index=run_index,
                        repeat_count=args.repeat,
                        window_seconds=args.window,
                        timeout_seconds=timeout_seconds,
                        raw_log=raw_log,
                    )
                    rows.append(row)
                    writer.writerow(row)
                    csv_file.flush()

                    drain_boards(boards, raw_log, profile_result_settle_seconds(profile_id))
                    force_recovery_profile(boards, DEFAULT_RECOVERY_PROFILE, raw_log)

            print_summary(rows)
            print("\nsweep complete")
        return 0
    finally:
        for board in boards:
            board.close()


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except serial.SerialException as exc:
        print(f"serial error: {exc}", file=sys.stderr)
        raise SystemExit(2)
    except KeyboardInterrupt:
        print("\ninterrupted", file=sys.stderr)
        raise SystemExit(130)
