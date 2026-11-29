#include "OtaDownloaderMode.h"

#include <ESP8266WiFi.h>
#include <Updater.h>
#include <umm_malloc/umm_heap_select.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include "BootSafety.h"
#include "OtaReport.h"
#include "led/ProgressRingAnimation.h"
#include "Global/Global.h"
#include "config.h"
#include "preferences.h"

namespace ota_downloader {

namespace {

// TLS receive buffer for the firmware download. We must use 16KB (the TLS maximum)
// because Cloudflare Pages does not reliably support MFLN (Max Fragment Length Negotiation)
// and sends full 16KB records for large files. This fits in our ~27KB downloader-mode
// heap because the BearSSL handshake transient memory (~4KB) is freed before Update.begin()
// allocates its flash buffer (~4KB).
constexpr int kDownloaderTlsRxBuffer = 16384;
constexpr int kDownloaderTlsTxBuffer = 512;
constexpr unsigned long kStreamIdleTimeoutMs = 20000UL;
// Retry in place: going back through a full boot needs a manifest check (TLS in
// the busy main app) before the next try.
constexpr uint8_t kDownloadAttempts = 3;
constexpr unsigned long kRetryDelayMs = 3000UL;

ProgressRingAnimation* g_progressRing = nullptr;  // owned by ledRing

U8G2* g_dlDisplay = nullptr;

void downloaderShowStatus(const char* line1, const char* line2 = nullptr) {
    if (!g_dlDisplay) {
        return;
    }
    g_dlDisplay->firstPage();
    do {
        g_dlDisplay->setFont(u8g2_font_helvR08_tr);
        int w = g_dlDisplay->getStrWidth("Firmware Update");
        g_dlDisplay->drawStr((128 - w) / 2, 12, "Firmware Update");
        g_dlDisplay->drawLine(0, 18, 128, 18);
        if (line1) {
            w = g_dlDisplay->getStrWidth(line1);
            g_dlDisplay->drawStr((128 - w) / 2, 34, line1);
        }
        if (line2) {
            w = g_dlDisplay->getStrWidth(line2);
            g_dlDisplay->drawStr((128 - w) / 2, 48, line2);
        }
    } while (g_dlDisplay->nextPage());
}

void downloaderShowProgress(const char* version, size_t cur, size_t total) {
    if (!g_dlDisplay) {
        return;
    }

    char title[32];
    snprintf(title, sizeof(title), "Installing v%s", version);
    char pct[8];
    unsigned p =
        (total > 0) ? (unsigned)(((unsigned long)cur * 100UL) / (unsigned long)total) : 0;
    snprintf(pct, sizeof(pct), "%u%%", p);

    g_dlDisplay->firstPage();
    do {
        g_dlDisplay->setFont(u8g2_font_helvR08_tr);
        int w = g_dlDisplay->getStrWidth(title);
        g_dlDisplay->drawStr((128 - w) / 2, 12, title);
        g_dlDisplay->drawLine(0, 20, 128, 20);

        g_dlDisplay->drawFrame(10, 32, 108, 14);
        if (total > 0) {
            int bw = (int)(104UL * cur / total);
            if (bw > 0) {
                g_dlDisplay->drawBox(12, 34, bw, 10);
            }
        }

        w = g_dlDisplay->getStrWidth(pct);
        g_dlDisplay->drawStr((128 - w) / 2, 60, pct);
    } while (g_dlDisplay->nextPage());
}

// Tracks what happened so the main app can log it after the reboot.
ota_report::Report g_report{};

void sampleHeap() {
    uint32_t h = ESP.getFreeHeap();
    if (h < g_report.heapMin) g_report.heapMin = (uint16_t)h;
}

bool fail(ota_report::Stage stage, int detail) {
    g_report.stage = (uint8_t)stage;
    g_report.detail = (int16_t)constrain(detail, -32768, 32767);
    return false;
}

void setRingProgress(size_t cur, size_t total) {
    if (g_progressRing && total > 0) {
        g_progressRing->setProgress((float)cur / (float)total);
        ledRing.update();
    }
}

// Reads the status line and headers. Returns the HTTP status, or <= 0 on error.
int readResponseHead(WiFiClientSecure& client) {
    char line[64];
    size_t len = 0;
    int status = 0;
    bool firstLine = true;
    unsigned long deadline = millis() + 10000UL;
    while (millis() < deadline) {
        if (!client.available()) {
            if (!client.connected()) return -1;
            delay(1);
            continue;
        }
        char c = (char)client.read();
        if (c == '\r') continue;
        if (c != '\n') {
            if (len < sizeof(line) - 1) line[len++] = c;
            continue;
        }
        line[len] = '\0';
        if (firstLine) {
            // "HTTP/1.1 200 OK"
            const char* sp = strchr(line, ' ');
            status = sp ? atoi(sp + 1) : 0;
            firstLine = false;
        } else if (len == 0) {
            return status;  // blank line: end of headers
        }
        len = 0;
    }
    return -2;  // timed out
}

bool downloadOnce(const char* url, const char* version, size_t expectedSize, const char* md5Hex) {
    const char* urlPath = url;
    if (strncmp(urlPath, "https://", 8) == 0) {
        urlPath += 8;
    } else if (strncmp(urlPath, "http://", 7) == 0) {
        urlPath += 7;
    }
    const char* slash = strchr(urlPath, '/');
    if (!slash) {
        slash = "/";
    }
    char host[64];
    size_t hostLen = slash > urlPath ? slash - urlPath : 0;
    if (hostLen >= sizeof(host)) {
        hostLen = sizeof(host) - 1;
    }
    strncpy(host, urlPath, hostLen);
    host[hostLen] = '\0';

    // Fresh client per attempt: a failed handshake leaves BearSSL state behind.
    WiFiClientSecure client;
    client.setInsecure();
    client.setBufferSizes(kDownloaderTlsRxBuffer, kDownloaderTlsTxBuffer);
    client.setTimeout(kStreamIdleTimeoutMs);
    sampleHeap();

    if (!client.connect(host, 443)) {
        sampleHeap();
        return fail(ota_report::Stage::TLS_CONNECT, client.getLastSSLError());
    }
    sampleHeap();

    client.print("GET ");
    client.print(slash);
    client.print(" HTTP/1.0\r\nHost: ");
    client.print(host);
    client.print("\r\nUser-Agent: IRHub-OTA/");
    client.print(version);
    client.print("\r\nConnection: close\r\n\r\n");

    int status = readResponseHead(client);
    if (status <= 0) {
        return fail(ota_report::Stage::HEADERS, status);
    }
    if (status != 200) {
        return fail(ota_report::Stage::HTTP_STATUS, status);
    }

    if (!Update.begin(expectedSize, U_FLASH)) {
        sampleHeap();
        return fail(ota_report::Stage::UPDATE_BEGIN, Update.getError());
    }
    if (md5Hex && *md5Hex) {
        Update.setMD5(md5Hex);
    }
    sampleHeap();

    uint8_t buf[512];
    size_t written = 0;
    unsigned long lastProgress = millis();
    unsigned long lastByteAt = millis();

    while (written < expectedSize) {
        int avail = client.available();
        if (avail <= 0) {
            if (!client.connected() || millis() - lastByteAt > kStreamIdleTimeoutMs) {
                break;
            }
            delay(1);
            continue;
        }
        size_t toRead = (size_t)avail < sizeof(buf) ? (size_t)avail : sizeof(buf);
        if (toRead > expectedSize - written) {
            toRead = expectedSize - written;
        }
        int n = client.read(buf, toRead);
        if (n <= 0) {
            break;
        }
        if (Update.write(buf, (size_t)n) != (size_t)n) {
            int err = Update.getError();
            Update.end(false);
            return fail(ota_report::Stage::FLASH_WRITE, err);
        }
        written += (size_t)n;
        lastByteAt = millis();
        if (millis() - lastProgress > 250) {
            sampleHeap();
            downloaderShowProgress(version, written, expectedSize);
            setRingProgress(written, expectedSize);
            lastProgress = millis();
        }
    }

    if (written != expectedSize) {
        Update.end(false);
        return fail(ota_report::Stage::STREAM, (int)(written / 1024));
    }
    if (!Update.end(true)) {
        return fail(ota_report::Stage::VERIFY, Update.getError());
    }
    downloaderShowProgress(version, expectedSize, expectedSize);
    setRingProgress(expectedSize, expectedSize);
    return true;
}

}  // namespace

[[noreturn]] void runDownloaderMode(const pending_ota::Slot& slot) {
    // We need every byte of heap for the 16KB TLS buffer.
    // Keep Serial disabled to save 512 bytes of RX/TX buffers.
    g_report = ota_report::Report{};
    g_report.heapStart = (uint16_t)ESP.getFreeHeap();
    g_report.heapMin = g_report.heapStart;
    {
        HeapSelectIram iram;
        g_report.iramFree = (uint16_t)ESP.getFreeHeap();
    }

    Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);

    // Use a local 1-page (128 bytes) display buffer instead of the global 1024-byte one
    if (DISPLAY_TYPE == DisplayType::SH1106) {
        static U8G2_SH1106_128X64_NONAME_1_HW_I2C sh1106(U8G2_R0, U8X8_PIN_NONE);
        g_dlDisplay = &sh1106;
    } else {
        static U8G2_SSD1306_128X64_NONAME_1_HW_I2C ssd1306(U8G2_R0, U8X8_PIN_NONE);
        g_dlDisplay = &ssd1306;
    }
    g_dlDisplay->begin();
    g_dlDisplay->setBusClock(400000);

    char installing[32];
    snprintf(installing, sizeof(installing), "Installing v%s", slot.version);
    downloaderShowStatus(installing, "Connecting Wi-Fi");

    ledRing.begin(NUM_LEDS, NEOPIXEL_PIN, LED_LAYOUT, LED_BACKEND);
    boot_safety::setLedReady(true);
    {
        auto ring = std::make_unique<ProgressRingAnimation>(NUM_LEDS, COLOR_INFO);
        g_progressRing = ring.get();
        ledRing.setAnimationImmediate(std::move(ring));
    }

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setSleepMode(WIFI_NONE_SLEEP);  // modem sleep drops packets mid-download
    WiFi.setAutoReconnect(true);
    WiFi.begin();  // uses stored SSID/PSK from flash

    unsigned long wifiDeadline = millis() + 30000UL;
    while (WiFi.status() != WL_CONNECTED && millis() < wifiDeadline) {
        delay(200);
    }

    bool ok = false;
    if (WiFi.status() != WL_CONNECTED) {
        fail(ota_report::Stage::WIFI, WiFi.status());
    } else {
        for (uint8_t attempt = 1; attempt <= kDownloadAttempts && !ok; ++attempt) {
            g_report.attempts = attempt;
            if (attempt == 1) {
                downloaderShowStatus(installing, "Downloading...");
            } else {
                char retry[24];
                snprintf(retry, sizeof(retry), "Retrying (%u/%u)...", (unsigned)attempt,
                         (unsigned)kDownloadAttempts);
                downloaderShowStatus(installing, retry);
                delay(kRetryDelayMs);
            }
            setRingProgress(0, 1);
            ok = downloadOnce(slot.url, slot.version, (size_t)slot.expected_size, slot.md5_hex);
            sampleHeap();
        }
    }

    if (ok) {
        g_report.stage = (uint8_t)ota_report::Stage::OK;
        g_report.detail = 0;
    }
    ota_report::write(g_report);

    // The ring was a progress bar owned by ledRing; don't touch it after this.
    g_progressRing = nullptr;
    if (ok) {
        downloaderShowStatus("Success!", "Restarting...");
        ledRing.solid(COLOR_SUCCESS);
        ledRing.finishTransition();
        delay(1500);
    } else {
        char why[24];
        snprintf(why, sizeof(why), "Error: %s", ota_report::stageName(g_report.stage));
        downloaderShowStatus("Update failed", why);
        ledRing.solid(COLOR_ERROR);
        ledRing.finishTransition();
        delay(3000);
    }
    ESP.restart();
    while (true) {
        delay(1000);
    }
}

}  // namespace ota_downloader
