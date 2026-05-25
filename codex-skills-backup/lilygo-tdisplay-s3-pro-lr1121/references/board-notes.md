# Board Notes

## Board

- LilyGO T-Display S3 Pro LR1121
- ESP32-S3 QFN56
- 16 MB flash
- 8 MB PSRAM
- USB VID/PID observed: `303A:1001`
- Serial port observed during smoke test: `COM6`

## Working Build Result

Command:

```powershell
py -3.12 -m platformio run
```

Result:

```text
RAM:   5.8% (used 19120 bytes from 327680 bytes)
Flash: 4.6% (used 304409 bytes from 6553600 bytes)
SUCCESS
```

## Working Upload Result

Command:

```powershell
py -3.12 -m platformio run --target upload --upload-port COM6
```

Observed upload details:

```text
Chip is ESP32-S3 (QFN56) (revision v0.2)
Features: WiFi, BLE, Embedded PSRAM 8MB (AP_3v3)
Crystal is 40MHz
USB mode: USB-Serial/JTAG
MAC: 98:a3:16:f5:5b:8c
Hash of data verified.
SUCCESS
```

## Working Serial Output

```text
LILYGO T-Display S3 Pro LR1121 minimal environment test
Chip model: ESP32-S3
CPU MHz: 240
Flash size: 16777216
PSRAM found: yes
Display init OK
heartbeat frame=1 heap=363664 psram=8386051 buttons=[0,0,0]
```

## Source Links

- LilyGO LR1121 wiki: https://wiki.lilygo.cc/get_started/en/Display/T-Display-S3-Pro-LR1121/T-Display-S3-Pro-LR1121.html
- LilyGO AMOLED PlatformIO project: https://github.com/Xinyuan-LilyGO/LilyGo-AMOLED-Series
- PlatformIO board docs: https://docs.platformio.org/page/boards/espressif32/T-Display-AMOLED.html
