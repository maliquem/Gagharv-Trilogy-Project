// Everything specific to The Legend of Heroes V (Ed5_xp.exe, built 2007-02-01).
#include "code_patch.h"
#include "host.h"
#include "layers.h"

namespace gag {

const Game kGame = {
    .discLabel = "ED5_DVD",
    .discFile = "ED5_XP\\ED5_DT11.DAT",
    .registryKey = "SOFTWARE\\FALCOM\\ED5_XP",
    .recognize = [] {
        return has_bytes(0x42A3D0, {0x81, 0xEC, 0x9C, 0x00, 0x00, 0x00, 0x53, 0x33}) && has_bytes(0x450C00, {0x83, 0xEC, 0x40, 0x53, 0x8B, 0x5C, 0x24, 0x48}) && has_bytes(0x42BD00, {0xA0, 0xFB, 0xEC, 0x4B, 0x00}) && layers_match();
    },
    .install = watch_layers,
    .owners = find_owners,
};

} // namespace gag
