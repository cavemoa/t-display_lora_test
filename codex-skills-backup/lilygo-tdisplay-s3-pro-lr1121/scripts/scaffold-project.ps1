param(
  [string]$Destination = "."
)

$ErrorActionPreference = "Stop"

$dest = Resolve-Path -LiteralPath $Destination
$root = Split-Path -Parent $PSScriptRoot

New-Item -ItemType Directory -Force -Path (Join-Path $dest "boards") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $dest "src") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $dest "scripts") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $dest ".vscode") | Out-Null

Copy-Item -LiteralPath (Join-Path $root "references/T-Display-AMOLED.json") -Destination (Join-Path $dest "boards/T-Display-AMOLED.json") -Force
Copy-Item -LiteralPath (Join-Path $root "scripts/check-env.ps1") -Destination (Join-Path $dest "scripts/check-env.ps1") -Force

@'
[platformio]
default_envs = t-display-s3-pro-lr1121
boards_dir = boards

[env:t-display-s3-pro-lr1121]
platform = espressif32@6.12.0
board = T-Display-AMOLED
framework = arduino
upload_speed = 921600
monitor_speed = 115200
monitor_filters =
    default
    esp32_exception_decoder
build_flags =
    -DBOARD_HAS_PSRAM
    -DARDUINO_USB_CDC_ON_BOOT=1
    -DCORE_DEBUG_LEVEL=1
    -DDISABLE_ALL_LIBRARY_WARNINGS
lib_deps =
    moononournation/GFX Library for Arduino @ 1.3.7
'@ | Set-Content -LiteralPath (Join-Path $dest "platformio.ini") -Encoding ascii

@'
{
  "recommendations": [
    "platformio.platformio-ide",
    "ms-vscode.cpptools"
  ]
}
'@ | Set-Content -LiteralPath (Join-Path $dest ".vscode/extensions.json") -Encoding ascii

@'
.pio/
.vscode/.browse.c_cpp.db*
.vscode/c_cpp_properties.json
.vscode/launch.json
.vscode/ipch/
compile_commands.json
'@ | Set-Content -LiteralPath (Join-Path $dest ".gitignore") -Encoding ascii

@'
#include <Arduino.h>
#include <Arduino_GFX_Library.h>

namespace {
constexpr uint8_t kDisplayPowerPin = 38;
constexpr uint16_t kDisplayWidth = 240;
constexpr uint16_t kDisplayHeight = 536;

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    6 /* CS */, 47 /* SCK */, 18 /* D0 */, 7 /* D1 */, 48 /* D2 */, 5 /* D3 */);
Arduino_GFX *gfx = new Arduino_RM67162(bus, 17 /* RST */, 0 /* rotation */);

uint32_t frame = 0;
uint32_t lastDrawMs = 0;

void setBrightness(uint8_t value) {
  bus->beginWrite();
  bus->writeC8D8(0x51, value);
  bus->endWrite();
}

void drawStatus() {
  gfx->fillScreen(BLACK);
  gfx->setTextColor(WHITE);
  gfx->setTextSize(2);
  gfx->setCursor(16, 28);
  gfx->println("T-Display S3");
  gfx->setCursor(16, 54);
  gfx->println("Pro LR1121");

  gfx->setTextSize(1);
  gfx->setCursor(16, 104);
  gfx->printf("Millis: %lu\n", static_cast<unsigned long>(millis()));
  gfx->setCursor(16, 124);
  gfx->printf("Frame:  %lu\n", static_cast<unsigned long>(frame));
  gfx->setCursor(16, 144);
  gfx->printf("PSRAM:  %s\n", psramFound() ? "OK" : "not found");
  gfx->setCursor(16, 164);
  gfx->printf("Free heap:  %lu\n", static_cast<unsigned long>(ESP.getFreeHeap()));
  gfx->setCursor(16, 184);
  gfx->printf("Free PSRAM: %lu\n", static_cast<unsigned long>(ESP.getFreePsram()));

  const int16_t x = 24 + (frame * 17) % (kDisplayWidth - 48);
  const int16_t y = 410 + (frame * 11) % 80;
  gfx->fillCircle(x, y, 16, gfx->color565(0, 180, 255));
  gfx->drawRect(0, 0, kDisplayWidth, kDisplayHeight, BLUE);
}
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(kDisplayPowerPin, OUTPUT);
  digitalWrite(kDisplayPowerPin, HIGH);

  Serial.println();
  Serial.println("LILYGO T-Display S3 Pro LR1121 minimal environment test");
  Serial.printf("Chip model: %s\n", ESP.getChipModel());
  Serial.printf("CPU MHz: %u\n", ESP.getCpuFreqMHz());
  Serial.printf("Flash size: %lu\n", static_cast<unsigned long>(ESP.getFlashChipSize()));
  Serial.printf("PSRAM found: %s\n", psramFound() ? "yes" : "no");

  if (!gfx->begin()) {
    Serial.println("Display init failed");
  } else {
    setBrightness(180);
    drawStatus();
    Serial.println("Display init OK");
  }
}

void loop() {
  if (millis() - lastDrawMs >= 1000) {
    lastDrawMs = millis();
    ++frame;
    drawStatus();
    Serial.printf("heartbeat frame=%lu heap=%lu psram=%lu\n",
                  static_cast<unsigned long>(frame),
                  static_cast<unsigned long>(ESP.getFreeHeap()),
                  static_cast<unsigned long>(ESP.getFreePsram()));
  }
}
'@ | Set-Content -LiteralPath (Join-Path $dest "src/main.cpp") -Encoding ascii

Write-Host "Scaffolded LilyGO T-Display S3 Pro LR1121 PlatformIO project at $dest"
Write-Host "Build with: py -3.12 -m platformio run"
