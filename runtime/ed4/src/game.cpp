// Everything specific to The Legend of Heroes IV (ED4_XP.EXE, built 2007-02-01).
#include "code_patch.h"
#include "host.h"
#include "iat_hook.h"
#include "labels.h"
#include "layers.h"
#include "movie.h"
#include "quick.h"
#include "runtime_util.h"
#include "text.h"
#include "theme.h"

#include <fstream>
#include <iterator>
#include <string>

namespace gag {

// The text is cut into letters by the C library of the game, which asks Windows for the code page when it starts.
// shortcut: a folder with an accent may confuse its path functions, move to a check of our own if a test shows it.
static UINT WINAPI Japanese() { return 932; }

// The record lasts two runs: one that ended in a crash is kept.
static void keep_crash() {
    const std::wstring& log = RuntimeLogger::instance().log_path();
    std::ifstream in((log + L".old").c_str(), std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    if (text.find("UNHANDLED EXCEPTION") == std::string::npos) return;
    std::ofstream((log.substr(0, log.find_last_of(L'\\') + 1) + L"gagharv_crash.log").c_str(), std::ios::binary | std::ios::app) << text << "\n";
}

const hd::Look kText{L"", 17, 14};

const Game kGame = {
    .discLabel = "ED4_DVD",
    .discFile = "ED4_XP\\LIB\\PICTURE.DAT",
    .registryKey = "SOFTWARE\\FALCOM\\ED4_XP",
    .recognize = [] {
        return has_bytes(0x4A1B00, {0x8B, 0x44, 0x24, 0x04, 0x53, 0x56, 0xA3}) && has_bytes(0x4A1E80, {0x81, 0xEC, 0x20, 0x03, 0x00, 0x00, 0x53}) && has_bytes(0x492090, {0x8B, 0x44, 0x24, 0x04, 0x81, 0xEC}) && layers_match() && text_matches() && labels_match() && quick_matches() && movies_match();
    },
    .install = [] {
        keep_crash();
        patch_module_iat(GetModuleHandleW(nullptr), "KERNEL32.dll", "GetACP", reinterpret_cast<void*>(&Japanese), nullptr);
        watch_layers();
        watch_text();
        watch_labels();
        watch_field();
    },
    .owners = find_owners,
    .text = &kText,
    .may_hurry = may_hurry,
    .music = [](DWORD flags, DWORD bytes) { return flags != 0x180 || bytes == 0x80000; }, // the game asks for one buffer for the music and one, smaller, for all the effects; other flags are the sound of a video
    .without_interface = without_interface,
    .theme = menu_theme,
    .save_folder = save_folder,
    .history = true,
    .film = movie_film,
};

} // namespace gag
