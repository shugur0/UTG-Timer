#pragma once
// Self-contained FIPS 180-4 SHA-256 utility used for Release screenshot
// verification codes (when built by GitHub Actions with UTG_BUILD_LABEL and a private
// repository secret UTG_MATCH_SECRET).
// Zero external dependencies; 100% open and auditable.

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#ifndef UTG_BUILD_LABEL
#define UTG_BUILD_LABEL "local build"
#endif

#ifndef UTG_MATCH_SECRET
#define UTG_MATCH_SECRET ""
#endif

namespace utg_speed {

inline std::array<uint8_t, 32> sha256Bytes(const uint8_t* data, size_t len) {
    static constexpr uint32_t K[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
    };
    auto rotr = [](uint32_t x, uint32_t n) -> uint32_t { return (x >> n) | (x << (32u - n)); };

    uint32_t h[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };

    // Pad message: 0x80, zero bytes until len % 64 == 56, then 64-bit big-endian bit length
    std::vector<uint8_t> msg(data, data + len);
    msg.push_back(0x80u);
    while ((msg.size() % 64) != 56) msg.push_back(0x00u);
    uint64_t bitLen = static_cast<uint64_t>(len) * 8ull;
    for (int i = 7; i >= 0; --i) {
        msg.push_back(static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFFu));
    }

    uint32_t w[64];
    for (size_t chunk = 0; chunk < msg.size(); chunk += 64) {
        for (int i = 0; i < 16; ++i) {
            size_t o = chunk + static_cast<size_t>(i) * 4;
            w[i] = (static_cast<uint32_t>(msg[o]) << 24) |
                   (static_cast<uint32_t>(msg[o + 1]) << 16) |
                   (static_cast<uint32_t>(msg[o + 2]) << 8) |
                   (static_cast<uint32_t>(msg[o + 3]));
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t temp1 = hh + S1 + ch + K[i] + w[i];
            uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = S0 + maj;

            hh = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    std::array<uint8_t, 32> out{};
    for (int i = 0; i < 8; ++i) {
        out[i * 4 + 0] = static_cast<uint8_t>((h[i] >> 24) & 0xFFu);
        out[i * 4 + 1] = static_cast<uint8_t>((h[i] >> 16) & 0xFFu);
        out[i * 4 + 2] = static_cast<uint8_t>((h[i] >> 8) & 0xFFu);
        out[i * 4 + 3] = static_cast<uint8_t>(h[i] & 0xFFu);
    }
    return out;
}

inline std::string sha256HexUpper(const std::string& input) {
    auto d = sha256Bytes(reinterpret_cast<const uint8_t*>(input.data()), input.size());
    static constexpr char HEX[] = "0123456789ABCDEF";
    std::string out(64, '0');
    for (size_t i = 0; i < 32; ++i) {
        out[i * 2]     = HEX[(d[i] >> 4) & 0x0F];
        out[i * 2 + 1] = HEX[d[i] & 0x0F];
    }
    return out;
}

inline std::string currentBuildLabel() {
    return std::string(UTG_BUILD_LABEL);
}

inline bool isReleaseBuild() {
    return currentBuildLabel().rfind("release", 0) == 0;
}

// Returns current UTC minute stamp as "YYYYMMDDHHMM" (12 digits) for anti-replay match hashing.
inline std::string currentUtcMinuteStamp() {
    std::time_t now = std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d%02d%02d",
                  utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday,
                  utc.tm_hour, utc.tm_min);
    return std::string(buf);
}

// Computes a 6-character match verification code ("XXX-XXX") from the exact values displayed on
// the summary card + UTC finish minute + compile-time UTG_MATCH_SECRET. Returns "" if no secret.
// speedStatus: 0 = uncalibrated, 1 = verified, 2 = unverified (read rate < 50%).
inline std::string computeMatchVerifyCode(
    const std::string& buildLabel,
    int64_t runnerMs, int64_t taggerMs, int64_t pauseMs, int64_t penaltyMs,
    int violationCount, int roundsPlayed, int speedStatus,
    const std::string& utcMinuteStamp,
    const std::string& secretOverride = "")
{
    std::string secret = secretOverride.empty() ? std::string(UTG_MATCH_SECRET) : secretOverride;
    if (secret.empty()) return "";

    char buf[256];
    std::snprintf(buf, sizeof(buf), "UTG3|%s|%.1f|%.1f|%.1f|%.1f|%d|%d|%d|%s",
                  buildLabel.c_str(),
                  runnerMs / 1000.0,
                  taggerMs / 1000.0,
                  pauseMs / 1000.0,
                  penaltyMs / 1000.0,
                  violationCount,
                  roundsPlayed,
                  speedStatus,
                  utcMinuteStamp.c_str());
    std::string keyed = secret + "|" + std::string(buf) + "|" + secret;
    std::string hex = sha256HexUpper(keyed);
    return hex.substr(0, 3) + "-" + hex.substr(3, 3);
}

// Formats the one-click copy/paste string for Discord /submit:
//   UTG3|<buildLabel>|<runner>|<tagger>|<pause>|<penalty>|<violations>|<rounds>|<utcStamp>|<code>
inline std::string formatBotMatchString(
    const std::string& buildLabel,
    int64_t runnerMs, int64_t taggerMs, int64_t pauseMs, int64_t penaltyMs,
    int violationCount, int roundsPlayed,
    const std::string& utcMinuteStamp,
    const std::string& verifyCode)
{
    char buf[256];
    std::snprintf(buf, sizeof(buf), "UTG3|%s|%.1f|%.1f|%.1f|%.1f|%d|%d|%s|%s",
                  buildLabel.c_str(),
                  runnerMs / 1000.0,
                  taggerMs / 1000.0,
                  pauseMs / 1000.0,
                  penaltyMs / 1000.0,
                  violationCount,
                  roundsPlayed,
                  utcMinuteStamp.c_str(),
                  verifyCode.empty() ? "LOCAL" : verifyCode.c_str());
    return std::string(buf);
}

} // namespace utg_speed
