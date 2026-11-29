#pragma once

#include <Arduino.h>
#include <stdint.h>

#include "PendingOta.h"

// Result of the last downloader-mode run, kept in RTC memory across the reboot
// that follows it. Downloader mode runs without Serial (every byte of heap goes
// to TLS), so this is how the main app learns why an update failed.
namespace ota_report {

enum class Stage : uint8_t {
    OK = 0,
    WIFI,          // never joined Wi-Fi
    TLS_CONNECT,   // TCP/TLS connect failed (detail = BearSSL error)
    HTTP_STATUS,   // non-200 response (detail = status code)
    HEADERS,       // headers timed out / malformed
    UPDATE_BEGIN,  // Update.begin failed (detail = Update error)
    STREAM,        // connection dropped or stalled mid-download (detail = bytes / 1024)
    FLASH_WRITE,   // Update.write short (detail = Update error)
    VERIFY,        // Update.end failed: MD5 / size (detail = Update error)
};

struct Report {
    uint32_t magic;
    uint8_t stage;
    uint8_t attempts;
    int16_t detail;
    uint16_t heapStart;  // free DRAM heap entering downloader mode
    uint16_t heapMin;    // lowest free DRAM heap seen
    uint16_t iramFree;   // free IRAM heap entering downloader mode
    uint16_t reserved;
    uint32_t checksum;
};
static_assert(sizeof(Report) % 4 == 0, "RTC writes are in dwords");

constexpr uint32_t kMagic = 0x07A0E5E1;
// Right after the pending-OTA slot; RTC user memory is 128 dwords.
constexpr uint32_t kRtcDwordOffset = pending_ota::kRtcDwordOffset + sizeof(pending_ota::Slot) / 4;
static_assert(kRtcDwordOffset + sizeof(Report) / 4 <= 128, "Report must fit in RTC user memory");

inline uint32_t checksumOf(const Report& r) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&r);
    uint32_t c = 0x811C9DC5u;
    for (size_t i = 0; i < offsetof(Report, checksum); i++) c = (c ^ p[i]) * 0x01000193u;
    return c;
}

inline void write(Report r) {
    r.magic = kMagic;
    r.checksum = checksumOf(r);
    ESP.rtcUserMemoryWrite(kRtcDwordOffset, reinterpret_cast<uint32_t*>(&r), sizeof(r));
}

/// Reads and clears the last report. False if there is none.
inline bool take(Report& out) {
    if (!ESP.rtcUserMemoryRead(kRtcDwordOffset, reinterpret_cast<uint32_t*>(&out), sizeof(out))) {
        return false;
    }
    if (out.magic != kMagic || checksumOf(out) != out.checksum) return false;
    Report blank{};
    ESP.rtcUserMemoryWrite(kRtcDwordOffset, reinterpret_cast<uint32_t*>(&blank), sizeof(blank));
    return true;
}

inline const char* stageName(uint8_t stage) {
    switch (static_cast<Stage>(stage)) {
        case Stage::OK: return "ok";
        case Stage::WIFI: return "wifi";
        case Stage::TLS_CONNECT: return "tls-connect";
        case Stage::HTTP_STATUS: return "http-status";
        case Stage::HEADERS: return "headers";
        case Stage::UPDATE_BEGIN: return "update-begin";
        case Stage::STREAM: return "stream";
        case Stage::FLASH_WRITE: return "flash-write";
        case Stage::VERIFY: return "verify";
    }
    return "unknown";
}

}  // namespace ota_report
