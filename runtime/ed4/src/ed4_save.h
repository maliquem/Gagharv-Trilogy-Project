// Pure header parser for ED4 save headers: line 1 is `ED4C <level> "<place>"` (CP932 or UTF-8),
// plus an x86 MinGW-safe Win32 SEH guard for calling MSVC functions that may throw (e.g. 0xE06D7363).
#pragma once

#include <windows.h>

#include <cctype>
#include <csetjmp>
#include <cstddef>
#include <cstring>
#include <string>

namespace gag {

namespace detail {

struct SehFrame {
    SehFrame* next;
    void* handler;
    jmp_buf env;
};

using RtlUnwindFn = void(WINAPI*)(void*, void*, EXCEPTION_RECORD*, void*);

inline void invoke_rtl_unwind(void* targetFrame, EXCEPTION_RECORD* rec) {
    static const RtlUnwindFn kUnwind =
        reinterpret_cast<RtlUnwindFn>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "RtlUnwind"));
    if (!kUnwind) return;
#if defined(__i386__)
    // RtlUnwind on x86 may clobber ebx/esi/edi; preserve them explicitly around the stdcall invocation.
    asm volatile(
        "pushl %%ebx\n\t"
        "pushl %%esi\n\t"
        "pushl %%edi\n\t"
        "pushl $0\n\t"
        "pushl %1\n\t"
        "pushl $0\n\t"
        "pushl %0\n\t"
        "call *%2\n\t"
        "popl %%edi\n\t"
        "popl %%esi\n\t"
        "popl %%ebx\n\t"
        :
        : "r"(targetFrame), "r"(rec), "r"(kUnwind)
        : "eax", "ecx", "edx", "memory", "cc");
#endif
}

inline EXCEPTION_DISPOSITION __cdecl seh_guard_handler(
    EXCEPTION_RECORD* rec, void* establisherFrame, CONTEXT*, void*) {
    if (rec->ExceptionFlags & (EXCEPTION_UNWINDING | EXCEPTION_EXIT_UNWIND)) {
        return ExceptionContinueSearch;
    }
    invoke_rtl_unwind(establisherFrame, rec);
    auto* const frame = static_cast<SehFrame*>(establisherFrame);
    longjmp(frame->env, 1);
    return ExceptionContinueSearch;
}

} // namespace detail

// Runs fn(ctx) inside an x86 SEH fs:[0] guard; returns false if an MSVC C++ exception or fault is caught.
// Marked noinline so stack/frame pointers and fs:[0] state remain well-defined under -O2.
__attribute__((noinline)) inline bool seh_guarded_call(void (*fn)(void*), void* ctx) {
#if defined(__i386__)
    volatile bool ok = false;
    detail::SehFrame frame{};
    frame.handler = reinterpret_cast<void*>(&detail::seh_guard_handler);
    asm volatile("movl %%fs:0, %0" : "=r"(frame.next) : : "memory");
    asm volatile("movl %0, %%fs:0" : : "r"(&frame) : "memory");
    if (setjmp(frame.env) == 0) {
        fn(ctx);
        ok = true;
    }
    asm volatile("movl %0, %%fs:0" : : "r"(frame.next) : "memory");
    return ok;
#else
    fn(ctx);
    return true;
#endif
}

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
