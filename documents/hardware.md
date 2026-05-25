# Hardware Notes

## Board

- Target: LilyGO T-Display S3 Pro LR1121 / MVSRLora backplate.
- MCU: ESP32-S3.
- Display path from the official `Xinyuan-LilyGO/T-Display-S3-Pro` examples:
  - Display controller: ST7796U over SPI.
  - Resolution: 222 x 480.
  - SPI bus shared with display, SD, and LR1121: MISO GPIO8, MOSI GPIO17, SCLK GPIO18.
  - Display CS: GPIO39.
  - Display DC: GPIO9.
  - Display reset: GPIO47.
  - Backlight: GPIO48.
- Earlier project setup used a T-Display AMOLED/RM67162 QSPI configuration. That is not correct for the T-Display S3 Pro LR1121 hardware and leaves the Pro display blank.

## LR1121 Radio

Source: `Xinyuan-LilyGO/T-Display-S3-Pro-MVSRLora`, `libraries/private_library/pin_config.h`, `examples/LR1121_PingPong`, and `examples/LR1121_PingPong_2`.

- Module: HPD16E.
- Radio chip: LR1121.
- Bus: standard SPI.
- Pins:
  - BUSY: GPIO46
  - IRQ/INT: GPIO40
  - SCLK: GPIO18
  - MOSI: GPIO17
  - MISO: GPIO8
  - CS: GPIO7
  - RST: GPIO10
- TCXO: configured at 3.0 V.
- RF switch: LR11x0 DIO5/DIO6 table from LilyGO examples.
  - Call `setRfSwitchTable(...)` after `radio.begin()`, matching the LilyGO example order.
  - 868/915 MHz RX uses DIO5 high, DIO6 low.
  - 868/915 MHz TX uses DIO5 low, DIO6 high.
- Initial app profile:
  - Frequency: 915.0 MHz
  - Bandwidth: 500 kHz
  - Spreading factor: SF9
  - Coding rate: CR6
  - Sync word: 0xAB
  - LR1121 drive cap: 0 dBm on the PA board variant
  - Preamble: 16
  - CRC: enabled in this project

## Touch

Source: `examples/CST226SE` and `libraries/Arduino_DriveBus/src/touch_chip/Arduino_CST2xxSE.*`.

- Controller: CST226SE.
- Address: 0x5A.
- Bus:
  - SDA: GPIO5
  - SCL: GPIO6
- Reset: GPIO13.
- Interrupt: GPIO21.
- Local implementation reads the first finger:
  - Finger count: register 0x05, low nibble.
  - X high: register 0x01.
  - Y high: register 0x02.
  - X/Y low nibble: register 0x03.
  - Pressure: register 0x04.
  - Device ID: register 0x06.

## Haptic Motor

Source: `examples/Vibration_Motor`.

- Onboard vibration motor is driven by PWM on GPIO45.
- `RT9080_EN` / haptic power enable: GPIO42.
- PWM settings:
  - Channel: 2
  - Frequency: 12 kHz
  - Resolution: 8 bit
- The smoke firmware buzzes briefly at boot and when BOOT is pressed.

## Power / Battery

Source: `examples/SY6970` and `libraries/Arduino_DriveBus/src/power_chip/Arduino_SY6970.*`.

- Power chip: SY6970.
- Address: 0x6A.
- Bus:
  - SDA: GPIO5
  - SCL: GPIO6
- Local implementation initializes the same core settings as LilyGO:
  - Register 0x00 = 0x08
  - Register 0x02 = 0xDD
  - Register 0x07 = 0x8D
  - ADC measurement enabled by setting bits 7:6 on register 0x02.
- Readings exposed by firmware:
  - Device ID: register 0x14.
  - Input voltage: register 0x11, `2600 + raw * 100` mV.
  - Battery voltage: register 0x0E, `2304 + raw * 20` mV.
  - System voltage: register 0x0F, `2304 + raw * 20` mV.
  - Charging current: register 0x12, `raw * 50` mA.
  - Charge state and power-good bits: register 0x0B.

## Runtime Verification

Use the smoke environment first:

```powershell
py -3.12 -m platformio run -e t-display-s3-pro-lr1121-smoke --target upload --upload-port COM6
py -3.12 -m platformio device monitor --port COM6 --baud 115200
```

Expected smoke output includes:

- `display=ok`
- `touch=ok`
- `power=ok`
- `touch_ready=1`
- `power_ready=1`
- `battery_mv=...`
- `system_mv=...`
- changing `touch_x` and `touch_y` when the screen is touched

If touch or power reports failed, first confirm the board revision and I2C pins against the LilyGO MVSRLora source.
