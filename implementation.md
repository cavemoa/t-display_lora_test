# Implementation Plan

## Goal

Build a two-device cave LoRa field-test firmware for LilyGO T-Display S3 Pro LR1121 boards. One board runs as the unattended entrance unit, the other runs as the mobile unit. The app should measure and display link status while testing different LR1121 TX-power and spreading factor settings, then help identify the lowest-power two-way link that still works at each cave test position.

## Working Assumptions

- Firmware stays on the existing VS Code + PlatformIO + Arduino stack.
- PlatformIO commands use the known-good Surface Snapdragon workflow: `py -3.12 -m platformio ...`.
- The existing ESP32-S3 PlatformIO setup is preserved:
  - `espressif32@6.12.0`
  - custom `boards/T-Display-AMOLED.json`
  - `T-Display-AMOLED`
  - Arduino_GFX `1.3.7`
- The corrected T-Display-S3-Pro display setup is used:
  - ST7796U over SPI
  - 222 x 480
  - display CS GPIO39, DC GPIO9, reset GPIO47, backlight GPIO48
  - shared SPI MISO GPIO8, MOSI GPIO17, SCLK GPIO18
- The app targets two identical LilyGO T-Display S3 Pro LR1121 units.
- The first useful version is a test instrument, not the final multi-hop cave network.
- The target radio region is NZ/AU 915 MHz.
- LoRaMesher is preferred, but direct RadioLib is an acceptable fallback if LR1121 support is not clean.
- Both units should run the same firmware source with a build flag selecting entrance or mobile behavior.
- Initial logging should be over USB serial.
- The first adaptive target is minimum passing LR1121 TX power and minimum passing spreading-factor-plus-power.
- The attached HPD16E module diagram shows the LR1121 Sub-GHz PA outputs feeding the Sub-GHz TX match directly, so firmware now uses the LR1121 high-power Sub-GHz PA path with a conservative configured TX-power cap of 20 dBm.
- Profile tests should default to 30 seconds, with quick 10-second and confirm 60-second modes.
- Packets should reserve minimal future multi-hop fields now, while v1 behavior remains strictly two-node.
- Entrance behavior should be hybrid: continuous low-rate beacons for walking awareness, plus requested 10/30/60-second test windows for measurements.
- Default walking profile is `SF9`, `20 dBm`, `62.5 kHz`, with 500 kHz removed from the active profile set and 125 kHz kept only for comparison.

## Board Details From LilyGO MVSRLora Examples

- The LilyGO `T-Display-S3-Pro-MVSRLora` examples identify the LoRa module as HPD16E using an LR1121 radio over standard SPI.
- LR1121 pins from `libraries/private_library/pin_config.h`:
  - `LR1121_BUSY`: GPIO46
  - `LR1121_INT`: GPIO40
  - `LR1121_SCLK`: GPIO18
  - `LR1121_MOSI`: GPIO17
  - `LR1121_MISO`: GPIO8
  - `LR1121_CS`: GPIO7
  - `LR1121_RST`: GPIO10
- The vibration motor is PWM driven on `VIBRATINO_MOTOR_PWM`, GPIO45.
- The LilyGO vibration example enables `RT9080_EN` on GPIO42 and drives the motor with LEDC PWM channel 2 at 12 kHz, 8-bit resolution.
- The touch controller is CST226SE on the shared I2C bus:
  - `IIC_SDA`: GPIO5
  - `IIC_SCL`: GPIO6
  - `TOUCH_RST`: GPIO13
  - `TOUCH_INT`: GPIO21
- The LilyGO LR1121 ping-pong example configures a 915 MHz LoRa test profile with bandwidth 500 kHz, SF9, coding rate 6, sync word `0xAB`, output power 22 dBm, preamble length 16, and CRC disabled. Firmware currently caps configured TX power at 20 dBm for conservative v1 testing.
- Another LilyGO LR1121 example shows TCXO setup with `radio.setTCXO(3.0)` and an RF-switch table for LR11x0 DIO5/DIO6.

## 1. Project Foundation

1. [x] Preserve and document the known-good PlatformIO environment.
   - Keep `platformio.ini` pinned to `espressif32@6.12.0`.
   - Keep Arduino_GFX pinned to `moononournation/GFX Library for Arduino @ 1.3.7`.
   - Keep the custom board file at `boards/T-Display-AMOLED.json`.
   - Add any new libraries cautiously and verify they compile with Arduino ESP32 core 2.x.

2. [x] Add a project README section for daily commands.
   - Build: `py -3.12 -m platformio run`
   - Upload: `py -3.12 -m platformio run --target upload --upload-port COM6`
   - Monitor: `py -3.12 -m platformio device monitor --port COM6 --baud 115200`
   - Device list: `py -3.12 -m platformio device list`

3. [x] Split the current smoke test into firmware modules.
   - `DisplayView`: display initialization and rendering.
   - `AppState`: role, run state, link state, current profile, counters, warnings.
   - `RadioService`: radio or mesh setup, send, receive, metrics.
   - `InputService`: touch and physical button handling.
   - `HapticService`: vibration or alert output.
   - `Config`: compile-time defaults and stored settings.

4. [x] Add a lightweight build sanity test.
   - Keep a small smoke-test path that can still verify display, PSRAM, serial, and board identity.
   - Build after each major milestone with `py -3.12 -m platformio run`.

## 2. Hardware Bring-Up

5. [x] Confirm LR1121 wiring for this exact T-Display S3 Pro LR1121 board.
   - Start from the LilyGO MVSRLora pin map: BUSY 46, INT 40, SCLK 18, MOSI 17, MISO 8, CS 7, RST 10.
   - Confirm RF-switch behavior and TCXO setup from the LilyGO LR1121 examples.
   - Record the confirmed pin map in `documents/hardware.md`.

6. [x] Implement touch controller support.
   - Use CST226SE over I2C on SDA 5 and SCL 6.
   - Use touch reset GPIO13 and touch interrupt GPIO21.
   - Add a minimal touch test screen.
   - Log raw touch coordinates and map them to display coordinates.

7. [x] Implement haptic motor support.
   - Use the onboard vibration motor on GPIO45.
   - Enable `RT9080_EN` on GPIO42 before driving the motor.
   - Use LEDC PWM, starting from LilyGO's 12 kHz, 8-bit example.
   - Add a short vibration alert test.

8. [x] Confirm battery and power-management visibility.
   - Check whether battery voltage/charge state is available through PMU or ADC.
   - Add battery display only if the signal is easily available and reliable.

## 3. LoRaMesher Compatibility Spike

9. [ ] Verify whether LoRaMesher can support LR1121 on this board.
   - Add LoRaMesher as a PlatformIO dependency in a test branch or small spike.
   - Check whether its current RadioLib integration exposes `LR1121`.
   - Attempt to compile a minimal two-node example for the LilyGO LR1121 hardware.

10. [ ] Decide the radio abstraction path after a short compatibility spike.
   - Preferred path: LoRaMesher works with LR1121 or can be adapted cleanly.
   - Approved fallback path: use RadioLib directly for the two-node test app, while keeping the app-level packet protocol compatible with a future LoRaMesher/multi-hop version.

11. [ ] Create a minimal radio ping test.
   - [x] Add dedicated RX/TX test build environments:
     - `t-display-s3-pro-lr1121-rxtx-entrance`
     - `t-display-s3-pro-lr1121-rxtx-mobile`
   - [x] Keep default mobile/entrance firmware conservative with RX disabled until the test build is verified.
   - [x] Confirm the RX/TX mobile build can auto-start LR1121 receive mode without freezing serial output.
   - [x] Entrance sends continuous low-rate periodic beacons.
   - [x] Mobile sends acknowledgements.
   - [x] Both sides show RX count, TX count, RSSI, SNR, packet loss, and last-seen age.
   - [x] Verify the test above ground before cave testing.
     - 2026-05-23: packet flow restored after moving `setRfSwitchTable(...)` after `radio.begin()`, matching LilyGO's example order.
     - 2026-05-23: 500 mm bench sweep passed profiles 1-11 in 10-second mode; profile 12 was marginal and passed a targeted 30-second run at 89.6% PDR on both boards.

12. [x] Record radio constraints.
   - Target NZ/AU 915 MHz first.
   - Enforce a conservative v1 firmware cap of 20 dBm configured LR1121 TX power on the HPD16E module.
   - Keep antenna gain/EIRP notes in the configuration docs for future higher-power modes.
   - Supported spreading factors, bandwidths, coding rates, and power levels.
   - Whether settings can change at runtime or require stopping/restarting the radio stack.
   - 2026-05-23: after forcing LR1121 high-power Sub-GHz PA mode and boosted RX gain, close-range RSSI improved from roughly -101 to -105 dBm to about -24 to -35 dBm.

## 4. Device Roles and Configuration

13. [x] Implement role selection.
   - Entrance mode.
   - Mobile mode.
   - Use the same firmware source for both units.
   - Select the default role with a PlatformIO build flag.
   - Later, add touch UI role override and store the role in non-volatile preferences.

14. [x] Define stable node identities.
   - Generate a short node ID from the full chip MAC.
   - Show the node ID on screen.
   - Include source/destination IDs in all packets.

15. [x] Define radio profile presets.
   - Use NZ/AU 915 MHz as the first frequency plan.
   - Start from the LilyGO example radio settings, but cap configured TX power at 20 dBm for conservative v1 testing.
   - Define lower-power variants below the 20 dBm cap.
   - Define SF sweep variants, for example SF7 to SF12 where supported.
   - Decide whether the field-test default should use CRC enabled even though LilyGO's simple example disables CRC.

16. [x] Add persistent settings.
   - Role.
   - Region/frequency.
   - Default test profile.
   - Auto-test enabled/disabled.
   - Haptic alert enabled/disabled.

## 5. Packet Protocol

17. [x] Define compact packet types.
   - `BEACON`: entrance announces current profile and sequence number.
   - `ACK`: mobile acknowledges a beacon and reports received metrics.
   - `PROBE`: either side requests a profile test.
   - `PROFILE_SET`: command to switch radio profile.
   - `PROFILE_RESULT`: outcome of a test window.
   - `STATUS`: battery, uptime, role, and app version.

18. [x] Add packet versioning.
   - Include protocol version in every packet.
   - Reject unsupported versions cleanly.
   - Show a visible warning if the two units run incompatible firmware.

19. [x] Add sequence numbers and timing.
   - Track missed packets.
   - Track round-trip time where available.
   - Track last two-way success time.
   - Use 30 seconds as the default profile-test duration.
   - Add quick 10-second and confirm 60-second profile-test modes.
   - Avoid relying only on one-way receive strength.

20. [x] Add payload encoding.
   - Start with fixed structs if both units share firmware.
   - Keep packet size small.
   - Reserve minimal future multi-hop fields now: protocol version, packet type, source node, destination node, sequence number, TTL, hop count, and profile ID.
   - Keep v1 behavior strictly two-node even though the fields exist.
   - Add CRC or integrity check if the selected radio layer does not already provide one.

## 6. Link Measurement Logic

21. [x] Implement baseline link status.
   - `No signal`: no recent packets from peer.
   - `One-way`: receiving peer but no acknowledgement.
   - `Two-way`: beacon and acknowledgement observed recently.
   - `Stable`: two-way link above threshold for a configured window.

22. [x] Track useful metrics.
   - RSSI.
   - SNR.
   - Packet delivery ratio over short and long windows.
   - Consecutive missed packets.
   - Current power, SF, bandwidth, and coding rate.
   - Test elapsed time.

23. [x] Implement loss detection.
   - Warn after a short missed-packet threshold.
   - Mark link lost after a longer threshold.
   - Trigger haptic feedback on the mobile unit when link state changes from two-way/stable to lost.

24. [x] Implement manual profile testing.
   - User selects a profile.
   - Both nodes switch to the selected profile.
   - Mobile requests a fixed test window from the entrance.
   - Entrance keeps low-rate beacons outside active test windows.
   - Entrance sends denser profile-aware measurement beacons during active test windows.
   - Use balanced 30-second windows by default, quick 10-second windows for fast scans, and confirm 60-second windows for marginal links.
   - Both boards show `TEST SET`, `TEST RUN`, and held `PASS`/`FAIL` states clearly.
   - Pass/fail is based on the requested test window PDR, not the rolling walking-status PDR.
   - Verified touchscreen-started 10-second and 30-second tests with serial monitoring:
     - 10-second test passed on both boards with held `PASS`.
     - 30-second test passed on both boards with held `PASS`.
   - Verified serial-started manual profile switching on the bench:
     - Mobile selected profile 2 (`NZ915-SF9-P17`) over USB serial while both radios stayed active on recovery profile 1.
     - Serial `test 10` coordinated both boards onto profile 2 for the test window.
     - Both boards reported `bench_result_pass` at 90.0% PDR, then recovered to profile 1.
   - Keep Codex in the loop for bench testing by using serial-triggered commands and dual-port monitoring where possible.

25. [x] Implement adaptive profile search.
   - Start from a conservative reliable profile.
   - Step down transmit power while maintaining two-way success.
   - Search for minimum passing transmit power.
   - Search for minimum passing spreading-factor-plus-power.
   - If power cannot go lower, step to a lower spreading factor where appropriate.
   - If the link fails, back off to the last known-good profile.
   - Record the minimum passing profile for the current location.
   - Add a web/serial range-test mode that sweeps 62.5 kHz profiles from lowest-margin settings toward higher-margin settings.
   - Stop the range test at the first passing profile and report that profile as the lowest stable profile.
   - Use profile-aware packet spacing so high-SF narrow-band tests do not transmit faster than their airtime permits.

26. [x] Add profile test safeguards.
   - Keep a recovery profile that both nodes return to after timeout.
   - Use clear countdowns before profile changes.
   - Avoid leaving the entrance unit stranded on an unreachable profile.

## 7. User Interface

27. [x] Design the main status screen.
   - Reduced the original bring-up screens to a cleaner four-screen UI: `MAIN`, `TEST`, `WAP`, and `DEBUG`.
   - Main screen shows role, node ID, link/radio state, RSSI, SNR, battery, and active profile.
   - Main screen includes a large touch button to start/stop transmission/radio activity.
   - Removed earlier bring-up artifacts from the normal screens.
   - Added a dedicated `WAP` screen for the local wireless access point state and toggle.

28. [x] Design the mobile walking screen.
   - Replaced the separate walking screen with the simplified main screen.
   - Prioritize readability while moving using high contrast, larger text, and fewer fields.
   - Use green/amber/red/blue state color bands sparingly.

29. [x] Design the entrance unattended screen.
   - Replaced the separate entrance screen with the same simplified main screen.
   - Entrance state is shown through role, TX/radio button state, link state, peer, and profile.

30. [x] Add touch controls.
   - Footer touch controls now use large `PREV` and `NEXT` buttons to scroll through `MAIN`, `TEST`, `WAP`, and `DEBUG`.
   - Main touch button toggles transmission/radio activity.
   - Test touch button starts/stops a test.
   - Test screen touch buttons select 10-second, 30-second, or 60-second test windows.
   - WAP touch button starts/stops the local Wi-Fi access point.
   - Debug touch button starts the radio when needed, otherwise toggles haptic feedback.

31. [x] Add physical-button fallback.
   - BOOT runs the primary action for the current screen.
   - Use IO12 for previous screen and IO16 for next screen.
   - Keep the app usable if touch calibration is poor underground.

32. [x] Add alert behavior.
   - Short buzz on packet received after link loss.
   - Repeating buzz when link is lost, with a sensible cooldown.
   - Optional screen flash or color change for noisy environments.

## 8. Data Recording

33. [x] Define a simple test log format.
   - Timestamp or uptime.
   - Role.
   - Profile.
   - Link state.
   - RSSI/SNR.
   - Packet counts and loss rate.
   - Test result.
   - Optional manually entered location index.
   - Current host CSV format includes timestamp, profile, run/window, overall result, connected-side PDR/RSSI/SNR/counts, peer result, peer confirmation state, and node IDs.
   - One-port field logs distinguish `PASS`, `PASS_OBSERVED`, `FAIL`, and `INCOMPLETE` so a missing peer result is not confused with a failed RF observation.

34. [x] Decide storage target.
   - Serial-only logs for the first version.
   - Optional SD card logging if the board SD interface is practical.
   - Optional display summary for field notes.
   - V1 storage target is USB serial plus host-side CSV/raw logs in `logs/`.

35. [x] Implement serial CSV logging.
   - Keep logs easy to paste into a spreadsheet.
   - Prefix human-readable logs separately from CSV rows.
   - Include firmware version and settings at boot.
   - Treat USB serial logging as the v1 logging target.
   - Add serial bench commands: `status`, `test 10`, `test 30`, `test 60`, `stop`, `radio on`, `radio off`, `wifi on`, `wifi off`, `wifi status`, and `screen main|test|wap|debug`.
   - Print `bench_result_pass` / `bench_result_fail` summary lines after serial or touch-started tests.
   - Add serial profile-selection commands before adding profile UI controls:
     - `profiles`
     - `profile`
     - `profile <id>`
     - `profile apply`
     - `profile next`
     - `profile prev`
   - Add read-only wireless dashboard support:
     - WAP is off by default at boot.
     - The WAP screen shows AP state, SSID, IP, client count, and password.
     - The board serves a simple dashboard at `http://192.168.4.1/` when AP is enabled.
     - JSON endpoints are available at `/api/status`, `/api/test`, and `/api/results`.
     - `/api/results` returns the RAM-only recent result history, including local pass/fail, peer pass/fail when known, profile, PDR, RSSI, SNR, missed packets, and RTT.
     - The `results` serial command prints the same result history JSON for bench debugging.
     - Dashboard controls now support selecting/applying the default walking profile, starting a range test, and stopping/recovering an active test.
     - JSON/control endpoints now include `/api/profile`, `/api/range-test`, and `/api/stop`.
   - Add host-side bench sweep automation in `scripts/bench_sweep.py`:
     - Drives the mobile board over USB serial.
     - Sweeps profile ranges such as `2-4` or explicit lists such as `2,3,4,10`.
     - Supports repeated runs per profile using `--repeat`.
     - Waits for both boards to report `bench_result_pass` or `bench_result_fail`.
     - Writes one combined CSV row per profile plus a raw serial log under `logs/`.
     - Forces both boards back to the active recovery profile before and after each profile test.
   - Add one-port field sweep automation in `scripts/field_sweep.py`:
     - Drives whichever board is connected over USB serial using `--label`.
     - Starts profile tests from the connected board while the peer board is remote and battery powered.
     - Runs a default profile-1 warmup to synchronize the remote mobile before requested tests.
     - Logs connected-side PDR, RSSI, SNR, RTT, returned peer pass/fail, and peer confirmation state.
     - Treats connected-side PASS with a missing peer result as `PASS_OBSERVED` by default, or `INCOMPLETE` when `--require-peer-result` is used.
     - Waits after peer/local results so firmware can finish repeated `PROFILE_RESULT` exchange and recover cleanly before the next profile.
     - Writes field CSV and raw serial logs under `logs/`.
   - Verified the first automated 10-second sweep for profiles 2-4:
     - Profile 2 passed on both boards at 100.0% PDR.
     - Profiles 3 and 4 failed on both boards and still recovered cleanly to profile 1.
   - Verified a full automated 30-second sweep for profiles 1-12 with the boards approximately 1 m apart on a table:
     - Profiles 1, 2, 5, 6, 7, 8, 9, and 10 passed on both boards.
     - Profiles 3, 4, 11, and 12 failed on both boards.
     - The sweep log is `logs/bench_sweep_20260522_202434.csv`.
   - Verified repeated 30-second runs for profiles 2-4 and 10-12:
     - Profile 2 passed 3/3.
     - Profiles 3, 4, 11, and 12 failed 0/3.
     - Profile 10 was marginal, passing 2/3 with average PDR 85.0%.
     - The repeat sweep log is `logs/bench_sweep_20260522_204134.csv`.
   - Verified post-PA-fix 30-second sweep for profiles 1-12 with the boards approximately 500 mm apart:
     - All profiles passed with close-range RSSI in the expected `-24` to `-35 dBm` range.
     - The sweep log is `logs/bench_sweep_20260523_213314.csv`.
   - Verified one-port mobile-connected field test at roughly 50 m line of sight:
     - Profiles 1-12 passed from the connected mobile board's observation.
     - Profiles 1-4 had peer-confirmed PASS results.
     - Profiles 5-12 were observed passes under the older script behavior and should be re-run for peer-confirmed field evidence.
     - The field log is `logs/field_sweep_20260524_050938.csv`.
   - Verified close-range protocol regression after hardening:
     - Profiles 9 and 10 both passed with peer confirmation.
     - The protocol check log is `logs/field_sweep_20260524_202303.csv`.

36. [ ] Add location/test markers.
   - Touch button to increment test site number.
   - Log each site transition.
   - Show current site number on the mobile display.

## 9. Field-Test Workflow

37. [ ] Define above-ground bench test procedure.
   - Flash both units.
   - Select entrance/mobile roles.
   - Confirm packets and acknowledgements.
   - Confirm display and haptic alerts.
   - Confirm profile switching and recovery.
   - Confirm 10-second, 30-second, and 60-second profile-test modes.

38. [ ] Define cave entrance setup procedure.
   - Start entrance unit.
   - Confirm it is transmitting.
   - Start mobile unit nearby.
   - Confirm two-way link before walking in.

39. [ ] Define walking test procedure.
   - At each site, stop and run auto profile search.
   - Record the lowest passing profile.
   - Continue walking until link loss.
   - Mark the loss point and last stable point.

40. [ ] Define recovery procedure.
   - If mobile loses signal, return toward last stable point.
   - Confirm haptic stops or link state returns.
   - Ensure both devices return to the recovery profile after profile-search timeout.

## 10. Verification Milestones

41. [ ] Milestone A: display smoke test remains working.
   - Build succeeds.
   - Upload succeeds.
   - Display shows status.
   - Serial heartbeat works.

42. [x] Milestone B: radio one-way ping works.
   - Entrance sends packets.
   - Mobile receives packets.
   - RSSI/SNR display updates.

43. [x] Milestone C: two-way ping works.
   - Mobile acknowledges entrance packets.
   - Entrance displays acknowledgement state.
   - Mobile displays two-way status.

44. [x] Milestone D: manual profile switching works.
   - Both devices change profile.
   - Both recover after timeout.
   - Failed profiles do not strand the test.

45. [x] Milestone E: adaptive search works.
   - Finds a known-good profile.
   - Steps toward lower power.
   - Backs off after failure.
   - Reports the minimum passing profile clearly.
   - 2026-05-27: serial-triggered `range 10` from the mobile board swept profile 12, then 11, then 10 after recovery-settle delays. Profiles 12 and 11 failed, profile 10 passed on both boards, and both boards recovered to profile 1.

46. [ ] Milestone F: field-ready build.
   - Large readable UI.
   - Touch start/stop.
   - Haptic loss alert.
   - Serial logs.
   - Recovery profile.
   - Basic usage notes in README.

## 11. Key Risks

47. [ ] LoRaMesher may not support LR1121 directly.
   - The current LoRaMesher README describes RadioLib-backed support for SX1262, SX1268, SX1276, SX1278, and SX1280.
   - The LilyGO T-Display S3 Pro LR1121 uses an LR1121 radio.
   - This must be tested before committing the app to LoRaMesher APIs.
   - RadioLib fallback is explicitly approved.

48. [ ] Runtime profile switching may require radio restart.
   - Adaptive SF/power testing may need to stop and rebuild the radio or mesh object.
   - The implementation should include timeout-based recovery.

49. [ ] Cave radio behavior may vary strongly by passage shape.
   - The app should report observed reliability, not assume distance alone predicts quality.
   - Measurements should be captured with enough context to compare sites.

50. [ ] Touch may be awkward in cave conditions.
   - Wet gloves, mud, and darkness may make touch unreliable.
   - Physical-button fallback should be included early.

51. [x] Haptic hardware is present.
   - The LilyGO MVSRLora example uses onboard vibration motor PWM on GPIO45.
   - Implementation still needs a production `HapticService`.

## 12. Questions To Answer Before Development

52. [x] Which radio frequency/region should this be built for?
   - Answer: NZ/AU 915 MHz.

53. [x] What transmit power cap should v1 enforce?
   - Answer: conservative default of 20 dBm configured LR1121 TX power on the HPD16E module, using the high-power Sub-GHz PA path.
   - Future work can add measured RF output, antenna-gain, and EIRP calculations if higher-power testing is needed.

54. [x] Is LoRaMesher a hard requirement, or is direct RadioLib acceptable if LoRaMesher does not support LR1121 cleanly?
   - Answer: RadioLib fallback is acceptable.

55. [x] Do both units need identical firmware with role selected on-screen, or is it acceptable to build separate entrance/mobile firmware images at first?
   - Answer: same firmware source, with a build flag selecting role.

56. [x] Does your T-Display S3 Pro LR1121 unit include built-in haptic/vibration hardware?
   - Answer: yes, onboard haptic motor.
   - LilyGO example: GPIO45 PWM, with `RT9080_EN` on GPIO42.

57. [x] Should the first version store logs only over USB serial, or should it write logs to SD card too?
   - Answer: USB serial logs at the start.

58. [x] What exact result do you want at each cave test site?
   - Answer: minimum passing LR1121 TX power and minimum passing SF plus TX power.

59. [x] How long should each profile test run?
   - Answer: balanced 30-second default.
   - Add quick 10-second mode and confirm 60-second mode.

60. [x] Should the entrance unit transmit continuously all the time, or only while the mobile unit requests/acknowledges a test?
   - Answer: hybrid behavior.
   - Use continuous low-rate beacons for walking awareness.
   - Use requested 10/30/60-second test windows for measurements.

61. [x] Do you want a simple two-node test only, or should the packet format already reserve fields for future multi-hop/node testing?
   - Answer: reserve minimal future multi-hop fields now.
   - Keep v1 behavior strictly two-node.

## Reference Notes

- LilyGO identifies this board as ESP32-S3 with 16 MB flash, 8 MB PSRAM, 2.33-inch ST7796U display with touch, and an LR1121 LoRa MVSRLora backplate.
- The current LoRaMesher README describes a C++20, RadioLib-backed mesh library with TDMA, routing, callbacks, `Send`, `SendBroadcast`, readiness checks, network status, routing table diagnostics, and role support.
- Board-specific implementation details should come from `Xinyuan-LilyGO/T-Display-S3-Pro-MVSRLora`, especially `libraries/private_library/pin_config.h`, `examples/LR1121_PingPong`, `examples/LR1121_PingPong_2`, `examples/CST226SE`, and `examples/Vibration_Motor`.
- For this repo, preserve the known-good local workflow and avoid plain `pio` unless its Python target has been checked.
