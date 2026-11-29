// WS2812B bit-bang for ESP8266 that meets the WS2812B-2020 datasheet timing.
//
// Adafruit NeoPixel's espShow() sends a "0" bit as 400 ns high (the 2020
// datasheet allows 220–380 ns) and a "1" bit's low as 450 ns (min 580 ns), so
// the small SMD LEDs on v3 sometimes read a 0 as a 1. platformio.ini links with
// -Wl,--wrap=espShow, which sends Adafruit's call here instead.
//
// Every variant uses it. v0 and v1 drive WS2812B 5050 strips (v1 is the dense
// 144 LED/m one); a 5050 decodes a bit from its high time, and ~320 ns "0" /
// 700 ns "1" sit inside both the old (400/800 ± 150 ns) and current WS2812B
// datasheet windows. Strip density doesn't change the timing.
//
// The Wi-Fi stack's NMI can still fire while interrupts are masked. If one
// stretches a high pulse, that bit (and the LED holding it) is wrong. We time
// every pulse; when one ran long we hold the line low past the latch time and
// send the whole frame again.

#if defined(ESP8266)

#include <Arduino.h>
#include <eagle_soc.h>

static_assert(F_CPU >= 160000000L, "WS2812B timing slack assumes a 160 MHz CPU");

namespace {

constexpr uint32_t cyclesForNs(uint32_t ns) {
    return static_cast<uint32_t>(static_cast<uint64_t>(F_CPU) * ns / 1000000000ULL);
}

// Datasheet (WS2812B-2020 V1.3): T0H 220–380, T1H 580–1000,
// T0L / T1L 580–1000, reset > 280 µs.
constexpr uint32_t kT0H = cyclesForNs(280);      // + loop overhead ≈ 320 ns
constexpr uint32_t kT1H = cyclesForNs(700);
constexpr uint32_t kPeriod = cyclesForNs(1290);  // T0L ≈ 970 ns, T1L ≈ 590 ns
// A pulse more than this over target was stretched (an NMI): 280 + 100 keeps
// even a worst-case "0" inside 380 ns.
constexpr uint32_t kSlack = cyclesForNs(100);
constexpr uint32_t kLatch = cyclesForNs(300000);  // > 280 µs low = reset
constexpr int kAttempts = 3;

inline uint32_t cycles() __attribute__((always_inline));
inline uint32_t cycles() {
    uint32_t c;
    __asm__ __volatile__("rsr %0, ccount" : "=a"(c));
    return c;
}

// One frame. False if a pulse was stretched and the frame may be corrupt.
IRAM_ATTR bool sendFrame(uint32_t mask, const uint8_t* p, const uint8_t* end) {
    uint32_t start = cycles() - kPeriod;  // first bit may start at once
    for (; p < end; ++p) {
        const uint8_t pix = *p;
        for (uint8_t bit = 0x80; bit != 0; bit >>= 1) {
            const uint32_t high = (pix & bit) ? kT1H : kT0H;
            uint32_t c;
            while (((c = cycles()) - start) < kPeriod) {
            }
            GPIO_REG_WRITE(GPIO_OUT_W1TS_ADDRESS, mask);
            start = cycles();
            if (start - c > kSlack) {
                // Interrupted between the wait and the rising edge: the high
                // pulse began before `start`, so its length is unknown.
                GPIO_REG_WRITE(GPIO_OUT_W1TC_ADDRESS, mask);
                return false;
            }
            while ((cycles() - start) < high) {
            }
            GPIO_REG_WRITE(GPIO_OUT_W1TC_ADDRESS, mask);
            if ((cycles() - start) > high + kSlack) {
                return false;
            }
        }
    }
    while ((cycles() - start) < kPeriod) {
    }
    return true;
}

}  // namespace

// Called by Adafruit_NeoPixel::show() with interrupts already masked.
//
// Only 800 kHz strips on GPIO0–15 (every IR Hub variant: GPIO13). Not calling
// the original espShow lets the linker drop it, which keeps IRAM — and so the
// IRAM heap the OTA download's 16 KB TLS buffer lives in — at its old size.
extern "C" IRAM_ATTR void __wrap_espShow(uint16_t pin, uint8_t* pixels, uint32_t numBytes,
                                         uint8_t /*is800KHz*/) {
    if (pin >= 16) {
        return;  // GPIO16 isn't on the W1TS/W1TC registers
    }
    const uint32_t mask = 1UL << pin;
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        if (sendFrame(mask, pixels, pixels + numBytes)) {
            return;
        }
        // Hold low past the reset time so the LEDs latch, then start over.
        // An interrupt here only lengthens the low, so let Wi-Fi run meanwhile.
        const uint32_t saved = xt_rsil(0);
        const uint32_t t = cycles();
        while ((cycles() - t) < kLatch) {
        }
        xt_wsr_ps(saved);
    }
}

#endif  // ESP8266
