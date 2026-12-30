# The DLL of one game. Before it: OUTPUT (name of the DLL), DEF and SOURCES (its own files).
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "The games are 32-bit: build this with i686-w64-mingw32-g++")
endif()

# Enable C compiler next to CMAKE_CXX_COMPILER so vendored FluidSynth 2.6.4 + stb_vorbis compile cleanly
# without requiring callers (runtime/build.sh) to pass -DCMAKE_C_COMPILER.
if(NOT CMAKE_C_COMPILER)
    get_filename_component(_gag_tc_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    find_program(_gag_c_compiler NAMES i686-w64-mingw32-gcc i686-w64-mingw32-clang HINTS "${_gag_tc_dir}" NO_DEFAULT_PATH)
    if(_gag_c_compiler)
        set(CMAKE_C_COMPILER "${_gag_c_compiler}" CACHE FILEPATH "C compiler" FORCE)
    endif()
endif()
enable_language(C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(COMMON ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(REPO_ROOT "${COMMON}/../.." ABSOLUTE)
set(THIRD_PARTY "${REPO_ROOT}/third_party")

# --- FluidSynth 2.6.4 static build (C++11 OSAL, zero GLib, native DLS, Signalsmith, stb_vorbis SF3) ---
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(osal "cpp11" CACHE STRING "" FORCE)
set(enable-aufile OFF CACHE BOOL "" FORCE)
set(enable-dbus OFF CACHE BOOL "" FORCE)
set(enable-dsound OFF CACHE BOOL "" FORCE)
set(enable-floats OFF CACHE BOOL "" FORCE)
set(enable-ipv6 OFF CACHE BOOL "" FORCE)
set(enable-jack OFF CACHE BOOL "" FORCE)
set(enable-ladspa OFF CACHE BOOL "" FORCE)
set(enable-libinstpatch OFF CACHE BOOL "" FORCE)
set(enable-libsndfile OFF CACHE BOOL "" FORCE)
set(enable-midishare OFF CACHE BOOL "" FORCE)
set(enable-native-dls ON CACHE BOOL "" FORCE)
set(enable-network OFF CACHE BOOL "" FORCE)
set(enable-oboe OFF CACHE BOOL "" FORCE)
set(enable-openmp OFF CACHE BOOL "" FORCE)
set(enable-opensles OFF CACHE BOOL "" FORCE)
set(enable-oss OFF CACHE BOOL "" FORCE)
set(enable-pipewire OFF CACHE BOOL "" FORCE)
set(enable-portaudio OFF CACHE BOOL "" FORCE)
set(enable-pulseaudio OFF CACHE BOOL "" FORCE)
set(enable-readline OFF CACHE BOOL "" FORCE)
set(enable-sdl3 OFF CACHE BOOL "" FORCE)
set(enable-signalsmith OFF CACHE BOOL "" FORCE)
set(enable-wasapi OFF CACHE BOOL "" FORCE)
set(enable-waveout OFF CACHE BOOL "" FORCE)
set(enable-winmidi OFF CACHE BOOL "" FORCE)
set(FLUID_STB_VORBIS_SF3 ON CACHE BOOL "" FORCE)
set(FLUID_STB_VORBIS_DIR "${THIRD_PARTY}/stb" CACHE PATH "" FORCE)

add_subdirectory("${THIRD_PARTY}/fluidsynth" "${CMAKE_BINARY_DIR}/fluidsynth" EXCLUDE_FROM_ALL)

add_library(stb_vorbis_sf3 STATIC "${THIRD_PARTY}/stb/stb_vorbis_wrap.c")
target_compile_options(stb_vorbis_sf3 PRIVATE -w)

include_directories(src ${COMMON})
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
set(_gag_warn_flags -Wall -Wextra -Wno-microsoft-exception-spec)

add_library(runtime SHARED ${SOURCES} ${DEF}
    ${COMMON}/host.cpp ${COMMON}/art.cpp ${COMMON}/disc.cpp ${COMMON}/dinput_com.cpp ${COMMON}/ddraw_com.cpp ${COMMON}/presenter.cpp ${COMMON}/hd_text.cpp ${COMMON}/sound.cpp ${COMMON}/midi_synth.cpp ${COMMON}/ui_sfx.cpp ${COMMON}/menu.cpp ${COMMON}/autosave.cpp
    ${COMMON}/config.cpp ${COMMON}/iat_hook.cpp ${COMMON}/png_writer.cpp ${COMMON}/input_mapper.cpp)
target_compile_options(runtime PRIVATE ${_gag_warn_flags})
target_link_libraries(runtime PRIVATE libfluidsynth stb_vorbis_sf3 d3d11 dxgi d3dcompiler user32 gdi32 usp10 advapi32 ole32 shell32 uuid windowscodecs)
target_link_options(runtime PRIVATE -static -static-libgcc -static-libstdc++)
set_target_properties(runtime PROPERTIES OUTPUT_NAME ${OUTPUT} PREFIX "")

# checks without the game: build/self_test.exe and build/midi_synth_test.exe
add_executable(self_test ${COMMON}/tests/self_test.cpp ${COMMON}/art.cpp ${COMMON}/ddraw_com.cpp ${COMMON}/disc.cpp ${COMMON}/autosave.cpp ${COMMON}/config.cpp ${COMMON}/input_mapper.cpp ${COMMON}/presenter.cpp ${COMMON}/hd_text.cpp ${COMMON}/sound.cpp ${COMMON}/midi_synth.cpp ${COMMON}/ui_sfx.cpp ${COMMON}/iat_hook.cpp ${COMMON}/menu.cpp)
target_compile_options(self_test PRIVATE ${_gag_warn_flags})
target_link_libraries(self_test PRIVATE libfluidsynth stb_vorbis_sf3 d3d11 dxgi d3dcompiler user32 gdi32 usp10 ole32 uuid windowscodecs)
target_link_options(self_test PRIVATE -static)

add_executable(midi_synth_test ${COMMON}/tests/midi_synth_test.cpp ${COMMON}/midi_synth.cpp ${COMMON}/sound.cpp ${COMMON}/disc.cpp ${COMMON}/iat_hook.cpp)
target_compile_options(midi_synth_test PRIVATE ${_gag_warn_flags})
target_link_libraries(midi_synth_test PRIVATE libfluidsynth stb_vorbis_sf3 user32 ole32 uuid)
target_link_options(midi_synth_test PRIVATE -static)
