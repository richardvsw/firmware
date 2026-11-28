// RiV XIAO Deck Meshtastic Variant
// Hardware: Seeed XIAO ESP32S3 + Wio-SX1262 baseboard + 2.8" ILI9341 SPI TFT (landscape 320x240) + XPT2046 touch
//           + BlackBerry style key matrix and 5-way joystick read through a PCF8575 on I2C
// Same wiring as RiV_xiao-s3-tft (radio, display, touch, SD card, I2C on D5/D6); the keyboard driver is in EncoderInputDriver.cpp.in.

#pragma once

// ─── USB ─────────────────────────────────────────────────────────────────────
#define USES_CDC_SERIAL

// ─── SPI (Wio-SX1262 hardware SPI bus, shared with ILI9341 + XPT2046 + SD) ────────
#define HW_SPI_SCK      7    // XIAO D8
#define HW_SPI_MISO     8    // XIAO D9
#define HW_SPI_MOSI     9    // XIAO D10
#define SPI_SCK         HW_SPI_SCK
#define SPI_MISO        HW_SPI_MISO
#define SPI_MOSI        HW_SPI_MOSI

// ─── LoRa SX1262 (Wio-SX1262 baseboard) ──────────────────────────────────────
#define USE_SX1262

#define LORA_SCK        HW_SPI_SCK
#define LORA_MISO       HW_SPI_MISO
#define LORA_MOSI       HW_SPI_MOSI
#define LORA_CS         41
#define LORA_RESET      42
#define LORA_DIO1       39
#define LORA_DIO2       38

#define SX126X_CS               LORA_CS
#define SX126X_DIO1             LORA_DIO1
#define SX126X_BUSY             40
#define SX126X_RESET            LORA_RESET
// DIO2 controls an antenna switch; DIO3 controls TCXO voltage (Wio-SX1262 baseboard)
#define SX126X_DIO2_AS_RF_SWITCH
#define SX126X_RXEN             38
#define SX126X_TXEN             RADIOLIB_NC
#define SX126X_DIO3_TCXO_VOLTAGE 1.8

// ─── ILI9341 Display (2.8" 320x240, shares SPI bus with LoRa) ────────────────
// Do NOT wire the LCD's SDO/MISO pin: the panel would keep driving the shared MISO line and the radio fails init.
#define TFT_SCK         HW_SPI_SCK
#define TFT_MOSI        HW_SPI_MOSI
#define TFT_MISO        HW_SPI_MISO
#define TFT_CS          1    // XIAO D0
#define TFT_DC          2    // XIAO D1
#define TFT_RST         -1   // LCD RESET wired to the XIAO EN pad
#define TFT_BL          4    // XIAO D3, backlight PWM

// ─── XPT2046 Touch Controller (shares SPI bus, polling mode — no IRQ pin) ────
#define TOUCH_CS        5    // XIAO D4
#define SCREEN_TOUCH_INT -1  // not wired, polled via SPI

// ─── SD card (SPI, shares the bus; only CS needed) ───────────────────────────
#define SDCARD_CS       44   // XIAO D7

// ─── I2C: PCF8575 (key matrix + joystick) at 0x20 ────────────────────────────
#define I2C_SDA         43   // XIAO D6
#define I2C_SCL         6    // XIAO D5

// ─── Button ──────────────────────────────────────────────────────────────────
#define BUTTON_PIN      21   // XIAO user LED / Wio user button (GPIO21); unused, input broker is excluded
#define BUTTON_NEED_PULLUP

// ─── Power ───────────────────────────────────────────────────────────────────
// No PMU — USB powered or raw LiPo with external regulator
#undef HAS_AXP192
#undef HAS_AXP2101

// ─── Not fitted: RTC / buzzer / WS2812 / GPS / joystick centre wire (Enter on the keys is OK; D2 is free) ─────
#undef HAS_RTC
#undef HAS_BUZZER
#undef HAS_WS2812
#undef HAS_GPS
#undef INPUTBROKER_MATRIX_TYPE

// ─── Misc ────────────────────────────────────────────────────────────────────
// Wio-SX1262 green LED on GPIO48: message notification LED (External Notification defaults)
