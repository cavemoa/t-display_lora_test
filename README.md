# T-Display LoRa Cave Test

Firmware for a pair of LilyGO T-Display S3 Pro LR1121 boards used to measure LoRa link quality in cave passages. One board runs as the entrance unit, and one board runs as the mobile unit. The goal is to find the lowest passing LR1121 TX-power and spreading-factor profile for each test position.

The current target region is NZ/AU 915 MHz. The attached HPD16E module diagram shows the LR1121 Sub-GHz PA outputs feeding the Sub-GHz TX match directly, so firmware uses the LR1121 high-power Sub-GHz PA path with a conservative configured TX-power cap of 20 dBm.

## Current Status

- Two-board RadioLib LR1121 link is working.
- Both boards use the same source code, with PlatformIO build flags selecting entrance or mobile role.
- The active UI has four touch screens: `MAIN`, `TEST`, `WAP`, and `DEBUG`.
- The bottom touch bar uses large `PREV` / `NEXT` buttons, matching IO12/IO16 physical navigation.
- Touch navigation, haptic feedback, visual feedback, and physical IO12/IO16 page navigation are working.
- The wireless access point is off by default and can be enabled from the `WAP` screen or serial.
- The mobile board can start 10, 30, or 60 second profile tests.
- The default walking profile is now `SF9`, `20 dBm`, `62.5 kHz`.
- Test packet cadence is profile-aware so narrow-band/high-SF profiles are not over-driven by a fixed one-second interval.
- The web dashboard can select the active/default walking profile and start a range test.
- The entrance board shows test-in-progress state even when the mobile board starts the test.
- Serial commands can select profiles, start tests, stop tests, force profile recovery, and run automated bench sweeps.
- Bench sweep logs are written to `logs/` as a combined CSV plus raw serial log.
- One-port field sweeps can now run from whichever board is connected over USB and distinguish peer-confirmed passes from connected-side-only observed passes.

## Hardware Layout

```mermaid
flowchart LR
    Laptop[Surface Snapdragon PC<br/>VS Code + PlatformIO]
    EntranceUSB[USB serial COM6]
    MobileUSB[USB serial COM7]
    Entrance[LilyGO T-Display S3 Pro LR1121<br/>Entrance board<br/>node DAD5]
    Mobile[LilyGO T-Display S3 Pro LR1121<br/>Mobile board<br/>node 76E6]

    Laptop <-->|build/upload/monitor| EntranceUSB
    Laptop <-->|build/upload/monitor| MobileUSB
    EntranceUSB --- Entrance
    MobileUSB --- Mobile
    Entrance <-->|LoRa packets<br/>915 MHz| Mobile
```

```mermaid
flowchart TB
    Board[LilyGO T-Display S3 Pro LR1121]
    ESP[ESP32-S3<br/>16 MB flash<br/>8 MB PSRAM]
    Display[ST7796U display<br/>222 x 480]
    Touch[CST226SE touch<br/>I2C SDA 5 / SCL 6]
    Radio[LR1121 LoRa radio<br/>HSPI]
    Haptic[Haptic motor<br/>EN 42 / PWM 45]
    Buttons[Physical buttons<br/>BOOT 0 / IO12 / IO16]
    USB[USB CDC serial<br/>115200 baud]

    Board --> ESP
    ESP --> Display
    ESP --> Touch
    ESP --> Radio
    ESP --> Haptic
    ESP --> Buttons
    ESP --> USB
```

Important pins:

| Function | Pin(s) |
|---|---|
| Display | CS 39, DC 9, RST 47, BL 48 |
| Shared SPI | SCLK 18, MOSI 17, MISO 8 |
| LR1121 | BUSY 46, IRQ 40, CS 7, RST 10 |
| Touch I2C | SDA 5, SCL 6, RST 13, INT 21 |
| Haptic | RT9080_EN 42, motor PWM 45 |
| Buttons | BOOT 0, previous IO12, next IO16 |

## Software Structure

```mermaid
flowchart TB
    Main[src/main.cpp<br/>app loop and orchestration]
    State[AppState<br/>role, link state, tests, counters]
    Display[DisplayView<br/>MAIN / TEST / WAP / DEBUG screens]
    Radio[RadioService<br/>LR1121 init, RX/TX, metrics]
    Input[InputService<br/>touch + buttons]
    Haptic[HapticService<br/>buzz feedback]
    Web[WebService<br/>manual Wi-Fi AP + dashboard]
    Power[PowerService<br/>battery/system readings]
    Settings[SettingsService<br/>preferences]
    Packets[Packet protocol<br/>BEACON / ACK / PROBE / PROFILE_SET / PROFILE_RESULT]
    Profiles[Radio profiles<br/>NZ/AU 915 MHz presets]

    Main --> State
    Main --> Display
    Main --> Radio
    Main --> Input
    Main --> Haptic
    Main --> Web
    Main --> Power
    Main --> Settings
    Radio --> Packets
    Radio --> Profiles
    State --> Profiles
    Display --> State
```

## Profile Test Flow

```mermaid
sequenceDiagram
    participant M as Mobile board
    participant E as Entrance board

    M->>E: Low-rate walking link already active on profile 1
    M->>M: Select profile and test window
    M->>E: PROBE(profile, 10/30/60s)
    M->>E: PROFILE_SET(profile, window)
    E->>M: PROFILE_SET(profile, window)
    Note over M,E: Both wait 3 seconds, then retune LR1121
    E-->>M: Profile-aware measurement beacons
    M-->>E: ACKs and metrics
    M->>E: Repeated PROFILE_RESULT(pass/fail)
    E->>M: Repeated PROFILE_RESULT(pass/fail)
    Note over M,E: Both recover to profile 1
```

## Radio Profiles

All current profiles use 915.0 MHz, coding rate 6, CRC on, preamble length 16, sync word `0xAB`, TCXO voltage 3.0 V, DIO5/DIO6 RF-switch control, forced LR1121 high-power Sub-GHz PA mode, and boosted RX gain. Firmware currently caps configured LR1121 TX power at 20 dBm.

The normal walking/test family is now 62.5 kHz bandwidth. This gives better link budget for cave passage testing than the earlier 500 kHz profiles, while keeping packets small and cadence controlled. Profile 1 is the default walking and recovery profile:

| ID | Name | BW | SF | TX Power | Purpose |
|---:|---|---:|---:|---:|---|
| 1 | `NZ915-B62-SF9-P20` | 62.5 kHz | SF9 | 20 dBm | Default walking/recovery baseline |
| 2-4 | `NZ915-B62-SF9-P17/P14/P10` | 62.5 kHz | SF9 | 17/14/10 dBm | Baseline lower-power checks |
| 5,10-12 | `NZ915-B62-SF7-P20/P17/P14/P10` | 62.5 kHz | SF7 | 20/17/14/10 dBm | Fastest/least robust family |
| 6,13-15 | `NZ915-B62-SF8-P20/P17/P14/P10` | 62.5 kHz | SF8 | 20/17/14/10 dBm | Faster than baseline |
| 7,16-18 | `NZ915-B62-SF10-P20/P17/P14/P10` | 62.5 kHz | SF10 | 20/17/14/10 dBm | More robust than baseline |
| 8,19-21 | `NZ915-B62-SF11-P20/P17/P14/P10` | 62.5 kHz | SF11 | 20/17/14/10 dBm | High-margin family |
| 9,22-24 | `NZ915-B62-SF12-P20/P17/P14/P10` | 62.5 kHz | SF12 | 20/17/14/10 dBm | Highest-margin/slowest family |
| 25-30 | `NZ915-B125-*` | 125 kHz | SF7/SF9/SF12 | selected powers | Comparison profiles |

500 kHz profiles have been removed from the active profile table. A small 125 kHz comparison set remains available for controlled checks.

The firmware estimates LoRa airtime per profile and spaces test packets accordingly. Faster profiles still use about a one-second interval; slow narrow-band profiles stretch the interval so transmissions do not overlap the packet airtime.

The range-test sweep checks 62.5 kHz profiles from the lowest-margin settings toward higher-margin settings. It stops at the first passing profile and reports that as the lowest stable profile for the current location.

## HPD16E/LR1121 RSSI Lesson

During early bench testing, the LoRa packet flow worked but RSSI was wildly too low for two boards sitting about 500 mm apart. We were seeing roughly `-101` to `-105 dBm`, which is plausible for a distant or obstructed link but not for a close-range table test. The boards could exchange packets, so SPI, IRQ, packet format, and basic TX/RX control were not completely broken. The problem was specifically in the RF-path configuration.

The misleading assumption was that this hardware should be treated like a LilyGO LR1121 board variant with an added front-end PA where `0 dBm` LR1121 drive produces about `22 dBm` RF output. That warning is valid for some PA-front-end designs, but the HPD16E module diagram for this board shows a different structure:

- `RFO_HP_LF` and `RFO_LP_LF` from the LR1121 feed the Sub-GHz `TX Match` directly.
- The matched TX path then goes through the DIO5/DIO6-controlled RF switch to the Sub1G antenna pad.
- The RX path goes through the same switch into the Sub-GHz RX match.
- The TCXO supply table shows `VTCXO = H`, `2.85V-3.15V`, so `3.0V` is the correct TCXO setting.

That means the firmware must select the LR1121's own high-power Sub-GHz PA path for normal Sub-GHz transmission. RadioLib's plain `setOutputPower(power)` call prefers the low-power PA for Sub-GHz values at or below 14 dBm. With the old `0 dBm` cap, the firmware was effectively using a low-power internal PA configuration instead of the HPD16E module's intended high-power Sub-GHz path.

The corrected firmware does the following in `RadioService`:

- Calls `radio.begin(...)` with the actual 915 MHz profile defaults and `kRadioTcxoVoltage`.
- Applies the RF switch table immediately after `radio.begin(...)`.
- Uses DIO5/DIO6 switch states from the HPD16E diagram:
  - TX: `DIO5=0`, `DIO6=1`
  - RX: `DIO5=1`, `DIO6=0`
- Calls `setTCXO(3.0)` and checks the result.
- Calls `setOutputPower(txPowerDbm, true)` so RadioLib forces the LR1121 high-power Sub-GHz PA.
- Enables `setRxBoostedGainMode(true)`.
- Caps configured LR1121 TX power at `20 dBm` for conservative v1 testing.

The diagnostic result was immediate. After forcing the high-power Sub-GHz PA path, close-range RSSI moved from roughly `-101` to `-105 dBm` to about `-24` to `-35 dBm`, depending on profile power. The full 30-second sweep in `logs/bench_sweep_20260523_213314.csv` passed all 12 profiles. This is the key RF bring-up lesson for this project: if close-range RSSI is around `-100 dBm`, first confirm PA path selection, RF switch table, and TCXO before assuming antenna damage or LoRa range limitations.

## Daily Commands

Use PowerShell and the known-good Python 3.12 PlatformIO path on this Surface Snapdragon PC. Avoid plain `pio`.

List connected boards:

```powershell
py -3.12 -m platformio device list
```

Build both RX/TX firmware images:

```powershell
py -3.12 -m platformio run -e t-display-s3-pro-lr1121-rxtx-entrance
py -3.12 -m platformio run -e t-display-s3-pro-lr1121-rxtx-mobile
```

Upload the current two-board firmware:

```powershell
py -3.12 -m platformio run -e t-display-s3-pro-lr1121-rxtx-entrance --target upload --upload-port COM6
py -3.12 -m platformio run -e t-display-s3-pro-lr1121-rxtx-mobile --target upload --upload-port COM7
```

Monitor one board manually:

```powershell
py -3.12 -m platformio device monitor --port COM6 --baud 115200
```

Run an automated two-board bench sweep:

```powershell
py -3.12 scripts\bench_sweep.py --entrance COM6 --mobile COM7 --profiles 2-4 --window 10
```

Run a full 30-second sweep of all profiles:

```powershell
py -3.12 scripts\bench_sweep.py --entrance COM6 --mobile COM7 --profiles 1-30 --window 30
```

Run repeated 30-second tests for marginal or failing profiles:

```powershell
py -3.12 scripts\bench_sweep.py --entrance COM6 --mobile COM7 --profiles 2-4,10-12 --window 30 --repeat 3
```

Run a one-port field sweep with only the mobile board connected to the PC:

```powershell
py -3.12 scripts\field_sweep.py --port COM7 --label mobile --profiles 1-12 --window 30
```

Run a one-port field sweep with only the entrance board connected to the PC:

```powershell
py -3.12 scripts\field_sweep.py --port COM6 --label entrance --profiles 1-12 --window 30
```

Use the first form when the mobile board stays with the PC and the entrance board is moved to a test distance. Use the second form when the entrance board stays with the PC and the mobile board is carried away. The connected board starts each test and logs what it can observe from the remote board. The field script runs a short profile-1 warmup by default to synchronize the remote board before the requested sweep. Use `--no-warmup` only when you deliberately want to skip that.

## Field Test Workflow

1. Flash both boards while they are near the PC.
2. Confirm the entrance board is on `COM6` and the mobile board has the mobile firmware.
3. Put both boards on recovery/default profile 1 before separating them.
4. Decide which board stays connected to the PC.
5. For the easiest live monitoring, keep the mobile board connected and move the entrance board to the test distance.
6. Keep the remote board powered on with its radio enabled; no USB connection is required.
7. Run `scripts\field_sweep.py` from the PC to start tests from the connected board.

The one-port field sweep records connected-side PDR, RSSI, SNR, RTT, and whether a peer `PROFILE_RESULT` came back from the remote board. It cannot capture the remote board's full local serial metrics unless the remote board is also connected to a second serial port.

## Serial Commands

Commands are typed into the board serial monitor or sent by `scripts/bench_sweep.py`.

| Command | Meaning |
|---|---|
| `help` | Print command list |
| `status` | Print current bench/status line |
| `results` | Print the current in-memory result history JSON |
| `profiles` | Print all profile definitions |
| `profile` | Print selected and active profile |
| `profile <id>` | Select a test profile without retuning immediately |
| `profile apply` | Retune active radio to the selected profile |
| `profile next` | Select the next profile |
| `profile prev` | Select the previous profile |
| `test 10` | Start a 10-second test |
| `test 30` | Start a 30-second test |
| `test 60` | Start a 60-second test |
| `range 10` | Start a 10-second-per-profile range test |
| `range 30` | Start a 30-second-per-profile range test |
| `range 60` | Start a 60-second-per-profile range test |
| `stop` | Stop/recover an active test |
| `radio on` | Enable radio activity |
| `radio off` | Disable radio activity |
| `wifi on` / `ap on` | Start the local wireless access point and web dashboard |
| `wifi off` / `ap off` | Stop the local wireless access point |
| `wifi status` / `ap status` | Print AP SSID, IP, client count, and password |
| `screen main` | Show main screen |
| `screen test` | Show test screen |
| `screen wap` | Show wireless access point screen |
| `screen debug` | Show debug screen |

`profile <id>` is intentionally low-risk: it changes the next requested test profile but does not immediately strand the board on a new active radio profile. `profile apply` exists for controlled serial recovery and automated bench testing.

## Wireless Dashboard

The `WAP` screen controls a local ESP32 SoftAP. It is deliberately off at boot to save power and reduce the chance of Wi-Fi activity affecting LoRa timing during measurements.

When enabled, the board creates an SSID using its role and node ID, for example:

- `CaveLink-MOBILE-76E6`
- `CaveLink-ENTRANCE-DAD5`

The password is `cavelink`. Connect a phone or laptop to the board's SSID and open `http://192.168.4.1/`.

The dashboard shows role, node ID, a browser-side RSSI strip chart, link state, test state, progress, profile, PDR, RSSI, SNR, missed packets, RTT, battery voltage, connected web clients, and the recent in-memory test result history. Result history is RAM-only and is cleared on reboot. The RSSI chart keeps the last 60 browser samples and resets if the page is refreshed.

The dashboard also has lightweight controls:

- Select and apply the default walking profile.
- Run a range test using the current 10/30/60 second window.
- Stop/recover an active test.

The control endpoints are:

- `/api/profile?id=<profile_id>`
- `/api/range-test?window=10|30|60`
- `/api/stop`

The same live data is also available as JSON from:

- `/api/status`
- `/api/test`

Recent results are available from:

- `/api/results`

Keep using LoRa as the test/control truth path. The web dashboard is a nearby visibility and control layer; range/pass/fail still comes from the two-node LoRa packet exchange.

## Bench Logs

The sweep script writes:

- `logs/bench_sweep_YYYYMMDD_HHMMSS.csv`: one combined result row per tested profile.
- `logs/bench_sweep_YYYYMMDD_HHMMSS.log`: raw timestamped serial lines from both boards.
- `logs/field_sweep_YYYYMMDD_HHMMSS.csv`: one-port field results from the connected board.
- `logs/field_sweep_YYYYMMDD_HHMMSS.log`: raw timestamped serial lines from the connected board.

The CSV includes profile, window length, pass/fail, PDR, RSSI, SNR, RX count, missed count, TX count, RTT, and node IDs for both boards.
When `--repeat` is used, the CSV also includes the run number and total run count.

For one-port field sweeps, `overall=PASS` means the connected board passed and a matching peer `PROFILE_RESULT=PASS` was received. `overall=PASS_OBSERVED` means the connected board passed but no peer result arrived before the script timeout; this is useful field evidence but not a full two-sided confirmation. `overall=FAIL` means either the connected board failed or the peer explicitly reported fail. `overall=INCOMPLETE` means the script did not see enough result data. Add `--require-peer-result` when a connected-side pass without peer confirmation should be treated as incomplete.

Close-range profile runs are useful for protocol regression only. With the boards on the same table, profiles `5-12` should not be interpreted as range or RF-margin evidence; use them to check profile switching, peer-result exchange, and recovery.

## Latest Field/Protocol Snapshot

Range-test firmware check: 2026-05-27.

Condition: both boards close together on the bench, mobile connected over USB serial. Serial command `range 10` swept the 62.5 kHz range order. Profiles 12 and 11 failed at the 10-second quick-test threshold, then profile 10 (`NZ915-B62-SF7-P17`) passed on both boards at 88.8% PDR. The range sequencer waited for recovery between profiles and stopped with profile 10 as the first passing, lowest stable profile for that run. Both boards recovered to profile 1 afterward.

One-port mobile-connected field test: `logs/field_sweep_20260524_050938.csv`.

Condition: mobile board connected to the PC, entrance board roughly 50 m away with approximate line of sight. The connected mobile board passed profiles `1-12` at 100.0% PDR. Profiles `1-4` had peer-confirmed results. Profiles `5-12` were connected-side passes but did not receive peer-result messages before the older script timeout, so they are best read as observed passes rather than two-sided confirmations.

Post-hardening close protocol check: `logs/field_sweep_20260524_202303.csv`.

Condition: both boards very close together, used only to verify script and firmware recovery behavior. Profiles `9` and `10` both passed with peer confirmation after adding repeated profile-result exchange and a post-result settle period in the one-port field script.

## Latest HP-PA Bench Snapshot

Bench condition: both boards approximately 500 mm apart on a table. Firmware uses the LR1121 high-power Sub-GHz PA path, a 20 dBm configured TX-power cap, boosted RX gain, TCXO at 3.0 V, and the DIO5/DIO6 RF switch table shown in the HPD16E module diagram.

Latest full 30-second sweep: `logs/bench_sweep_20260523_213314.csv`.

| Profile | Result | Mobile PDR | Mobile RSSI | Entrance PDR | Entrance RSSI | Notes |
|---:|---|---:|---:|---:|---:|---|
| 1 | PASS | 96.4% | -25.0 dBm | 96.2% | -24.0 dBm | SF9, 20 dBm recovery profile |
| 2 | PASS | 100.0% | -28.0 dBm | 100.0% | -27.0 dBm | SF9, 17 dBm |
| 3 | PASS | 100.0% | -31.0 dBm | 100.0% | -30.0 dBm | SF9, 14 dBm |
| 4 | PASS | 100.0% | -35.0 dBm | 100.0% | -34.0 dBm | SF9, 10 dBm |
| 5 | PASS | 100.0% | -25.0 dBm | 100.0% | -24.0 dBm | SF7, 20 dBm |
| 6 | PASS | 100.0% | -25.0 dBm | 100.0% | -24.0 dBm | SF8, 20 dBm |
| 7 | PASS | 100.0% | -25.0 dBm | 100.0% | -24.0 dBm | SF10, 20 dBm |
| 8 | PASS | 100.0% | -25.0 dBm | 100.0% | -24.0 dBm | SF11, 20 dBm |
| 9 | PASS | 100.0% | -25.0 dBm | 100.0% | -24.0 dBm | SF12, 20 dBm |
| 10 | PASS | 96.5% | -28.0 dBm | 96.5% | -28.0 dBm | SF7, 17 dBm |
| 11 | PASS | 100.0% | -31.0 dBm | 100.0% | -31.0 dBm | SF7, 14 dBm |
| 12 | PASS | 100.0% | -35.0 dBm | 100.0% | -34.0 dBm | SF7, 10 dBm |

This confirms the earlier `-101` to `-105 dBm` close-range RSSI was a PA-path configuration problem. The HPD16E module diagram shows the LR1121 `RFO_HP_LF` and `RFO_LP_LF` pins feeding the Sub-GHz TX match directly, so the firmware now selects the LR1121 high-power Sub-GHz PA instead of treating 0 dBm as an external-PA drive limit.

## Historical 0 dBm Bench Snapshot

These snapshots were captured before the HPD16E PA-path correction, when firmware capped LR1121 drive at 0 dBm and therefore used RadioLib's low-power PA selection. Keep them as historical diagnostics only.

The older table below predates the later 0 dBm diagnostic firmware and should be treated as a software-flow check only.

Bench condition: both boards approximately 1 m apart on a table.

Latest full 30-second sweep: `logs/bench_sweep_20260522_202434.csv`.

| Profile | Result | Mobile PDR | Entrance PDR | Notes |
|---:|---|---:|---:|---|
| 1 | PASS | 100.0% | 100.0% | SF9, former P20 recovery profile |
| 2 | PASS | 100.0% | 100.0% | SF9, former P17 |
| 3 | FAIL | 0.0% | 0.0% | SF9, former P14 |
| 4 | FAIL | 0.0% | 0.0% | SF9, former P10 |
| 5 | PASS | 100.0% | 100.0% | SF7, former P20 |
| 6 | PASS | 100.0% | 100.0% | SF8, former P20 |
| 7 | PASS | 100.0% | 100.0% | SF10, former P20 |
| 8 | PASS | 100.0% | 100.0% | SF11, former P20 |
| 9 | PASS | 100.0% | 100.0% | SF12, former P20 |
| 10 | PASS | 96.5% | 96.5% | SF7, former P17 |
| 11 | FAIL | 0.0% | 0.0% | SF7, former P14 |
| 12 | FAIL | 0.0% | 0.0% | SF7, former P10 |

This is a bench snapshot, not a field result. Treat it as a sanity check that profile switching, measurement, logging, and recovery are working.

Repeated marginal-profile sweep: `logs/bench_sweep_20260522_204134.csv`.

| Profile | Passes | Mobile Avg PDR | Entrance Avg PDR | Interpretation |
|---:|---:|---:|---:|---|
| 2 | 3/3 | 100.0% | 100.0% | Stable pass |
| 3 | 0/3 | 0.0% | 0.0% | Stable fail |
| 4 | 0/3 | 0.0% | 0.0% | Stable fail |
| 10 | 2/3 | 85.0% | 85.0% | Marginal |
| 11 | 0/3 | 0.0% | 0.0% | Stable fail |
| 12 | 0/3 | 0.0% | 0.0% | Stable fail |

## References

See [implementation.md](implementation.md) for the detailed development plan and current milestone state.

See [documents/hardware.md](documents/hardware.md) for the current pin map, local touch/power implementation notes, and smoke-test expectations.
