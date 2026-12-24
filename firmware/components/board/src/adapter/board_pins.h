#pragma once

// Guition ESP32-4848S040 pins and panel timing. Source and cross-checks: docs/HARDWARE.md.

#include <cstdint>

#include "driver/gpio.h"

namespace board {

// ST7701S RGB interface. Data pins in esp_lcd order: D0–D4 = B0–B4, D5–D10 = G0–G5, D11–D15 = R0–R4 (RGB565).
inline constexpr gpio_num_t kPinRgbDe = GPIO_NUM_18;
inline constexpr gpio_num_t kPinRgbVsync = GPIO_NUM_17;
inline constexpr gpio_num_t kPinRgbHsync = GPIO_NUM_16;
inline constexpr gpio_num_t kPinRgbPclk = GPIO_NUM_21;
inline constexpr gpio_num_t kPinsRgbData[16] = {
    GPIO_NUM_4,  GPIO_NUM_5,  GPIO_NUM_6,  GPIO_NUM_7,  GPIO_NUM_15,                // B0–B4
    GPIO_NUM_8,  GPIO_NUM_20, GPIO_NUM_3,  GPIO_NUM_46, GPIO_NUM_9,  GPIO_NUM_10,  // G0–G5
    GPIO_NUM_11, GPIO_NUM_12, GPIO_NUM_13, GPIO_NUM_14, GPIO_NUM_0,                 // R0–R4
};

// ST7701S 3-wire SPI, used only to send the init sequence; its SCL and SDA are then given to the micro SD card.
inline constexpr gpio_num_t kPinPanelSpiCs = GPIO_NUM_39;
inline constexpr gpio_num_t kPinPanelSpiScl = GPIO_NUM_48;
inline constexpr gpio_num_t kPinPanelSpiSda = GPIO_NUM_47;

// Micro SD card slot, SPI mode. CLK and MOSI are the ST7701S SPI's SCL and SDA (the panel ignores them while its CS
// is high); CS and MISO are the card's own.
inline constexpr gpio_num_t kPinSdCardCs = GPIO_NUM_42;
inline constexpr gpio_num_t kPinSdCardMosi = kPinPanelSpiSda;  // GPIO 47
inline constexpr gpio_num_t kPinSdCardClk = kPinPanelSpiScl;   // GPIO 48
inline constexpr gpio_num_t kPinSdCardMiso = GPIO_NUM_41;

// GT911 touch on I2C. INT and RST are not connected.
inline constexpr gpio_num_t kPinTouchSda = GPIO_NUM_19;
inline constexpr gpio_num_t kPinTouchScl = GPIO_NUM_45;

// Backlight PWM, active high.
inline constexpr gpio_num_t kPinBacklight = GPIO_NUM_38;

// Panel timing: the vendor demo's values (docs/HARDWARE.md). PCLK starts low; raise it only after the owner check.
inline constexpr uint16_t kPanelWidthPx = 480;
inline constexpr uint16_t kPanelHeightPx = 480;
inline constexpr uint32_t kPanelPclkHz = 12'000'000;
inline constexpr uint32_t kPanelHsyncPulseWidth = 8;
inline constexpr uint32_t kPanelHsyncBackPorch = 50;
inline constexpr uint32_t kPanelHsyncFrontPorch = 10;
inline constexpr uint32_t kPanelVsyncPulseWidth = 8;
inline constexpr uint32_t kPanelVsyncBackPorch = 20;
inline constexpr uint32_t kPanelVsyncFrontPorch = 10;

}  // namespace board
