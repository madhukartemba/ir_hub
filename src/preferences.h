#ifndef PREFERENCES_H
#define PREFERENCES_H

#include "LedEngine.h"

// Shades PixelEngine's Color doesn't name (values carried over from NeoRing).
namespace Palette {
constexpr uint32_t LightGreen = 0x80FF00;
constexpr uint32_t DarkGreen = 0x006400;
constexpr uint32_t DarkOrange = 0xCC7000;
constexpr uint32_t DarkRed = 0x8B0000;
constexpr uint32_t DarkBlue = 0x00008B;
constexpr uint32_t CornflowerBlue = 0x6495ED;
constexpr uint32_t RoyalBlue = 0x4169E1;
}  // namespace Palette

#define SEND_ON_COMMAND_COLOR Color::Green
#define SEND_OFF_COMMAND_COLOR Color::Red

#define COLOR_SUCCESS Color::Green
#define COLOR_SUCCESS_ALT Palette::LightGreen
#define COLOR_SUCCESS_DARK Palette::DarkGreen

#define COLOR_WARNING Color::Orange
#define COLOR_WARNING_DARK Palette::DarkOrange
#define COLOR_SETTINGS Color::Yellow

#define COLOR_ERROR Color::Red
#define COLOR_ERROR_DARK Palette::DarkRed

#define COLOR_HOME_SCREEN_WIFI_CONNECTED Color::White
#define COLOR_HOME_SCREEN_WIFI_DISCONNECTED Color::Red

#define COLOR_WIFI_INIT Color::Blue

#define COLOR_INFO Color::Blue
#define COLOR_INFO_DARK Palette::DarkBlue
#define COLOR_INFO_LIGHT Palette::CornflowerBlue
#define COLOR_INFO_ROYAL Palette::RoyalBlue

#define COLOR_DEFAULT Color::White
#define COLOR_OFF Color::Black

// LED ring (PixelEngine)
#define LED_FPS 60
// Breathe never dims below half brightness (NeoRing's default look).
#define LED_BREATHE_MIN_BRIGHTNESS 0.5f
// PixelEngine only sends a frame when it changes; re-send a still frame this
// often in case a glitch on the data line lit stray LEDs.
#define LED_KEEP_ALIVE_MS 5000

#define TIMEOUT_DURATION 20000

#endif  // PREFERENCES_H