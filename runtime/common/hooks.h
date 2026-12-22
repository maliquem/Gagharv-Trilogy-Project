#pragma once

#include "ddraw_com.h"

#include <windows.h>

namespace gag {

void install_runtime_hooks(HMODULE selfDll);
bool is_host_process();
DirectDrawCallbacks get_ddraw_callbacks();

} // namespace gag
