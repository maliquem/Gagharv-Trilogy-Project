#pragma once
#include <cstdint>
#include <string>

namespace gagharv::ui_sfx {

enum class Sound : uint8_t {
    Move = 0,
    Confirm = 1,
    Cancel = 2,
    Error = 3,
};

void init(const std::wstring& gameDir, bool headless);
void set_volume(float effects01, bool audible);
void play(Sound s);
void shutdown();

// Headless-safe diagnostics for self_test: returns number of sounds loaded from local ED5_DT05.DAT (0..4).
int loaded_ed5_count();

} // namespace gagharv::ui_sfx
