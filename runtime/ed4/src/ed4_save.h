// Pure header parser for ED4 save headers: line 1 is `ED4C <level> "<place>"` (CP932 or UTF-8).
#pragma once

#include <windows.h>

#include <cctype>
#include <cstddef>
#include <string>

namespace gag {

inline std::wstring decode_ed4_place(const char* s, size_t n) {
    if (!s || n == 0) return {};
    bool ascii = true;
    for (size_t i = 0; i < n; ++i) {
        if (static_cast<unsigned char>(s[i]) >= 0x80u) { ascii = false; break; }
    }
    if (ascii) return std::wstring(s, s + n);

    const auto try_cp = [&](UINT cp, DWORD flags) -> std::wstring {
        const int need = MultiByteToWideChar(cp, flags, s, static_cast<int>(n), nullptr, 0);
        if (need <= 0) return {};
        std::wstring out(static_cast<size_t>(need), L'\0');
        MultiByteToWideChar(cp, flags, s, static_cast<int>(n), out.data(), need);
        return out;
    };
    if (std::wstring utf = try_cp(CP_UTF8, MB_ERR_INVALID_CHARS); !utf.empty()) return utf;
    return try_cp(932, 0);
}

inline bool parse_ed4_save_header(const char* data, size_t len, int& outLevel, std::wstring& outPlace) {
    outLevel = 0;
    outPlace.clear();
    if (!data || len < 7) return false;
    size_t lineEnd = 0;
    while (lineEnd < len && lineEnd < 256 && data[lineEnd] != '\n' && data[lineEnd] != '\r') ++lineEnd;
    if (lineEnd < 7 || std::memcmp(data, "ED4C ", 5) != 0) return false;

    size_t p = 5;
    while (p < lineEnd && data[p] == ' ') ++p;
    if (p >= lineEnd || !std::isdigit(static_cast<unsigned char>(data[p]))) return false;
    int lv = 0;
    while (p < lineEnd && std::isdigit(static_cast<unsigned char>(data[p]))) {
        lv = lv * 10 + (data[p] - '0');
        if (lv > 999) lv = 999;
        ++p;
    }
    while (p < lineEnd && data[p] == ' ') ++p;
    if (p >= lineEnd || data[p] != '"') return false;
    const size_t q0 = p;
    size_t q1 = lineEnd;
    while (q1 > q0 + 1 && data[q1 - 1] != '"') --q1;
    if (q1 <= q0 + 1 || data[q1 - 1] != '"') return false;

    outLevel = lv;
    outPlace = decode_ed4_place(data + q0 + 1, (q1 - 1) - (q0 + 1));
    return true;
}

} // namespace gag
