#ifndef Pins_Arduino_h
#define Pins_Arduino_h

#include <stdint.h>
#include "variant.h"

// I2C: PCF8575 key matrix and joystick (XIAO D6 = SDA, D5 = SCL)
static const uint8_t SDA = I2C_SDA;
static const uint8_t SCL = I2C_SCL;

// SPI (shared by LoRa SX1262, ILI9341, XPT2046, SD card)
static const uint8_t SS   = LORA_CS;
static const uint8_t MOSI = HW_SPI_MOSI;
static const uint8_t MISO = HW_SPI_MISO;
static const uint8_t SCK  = HW_SPI_SCK;

#endif /* Pins_Arduino_h */
