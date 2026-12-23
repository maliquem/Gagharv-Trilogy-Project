#include "sound.h"

#include "runtime_util.h"

#include <mmsystem.h>
#include <dsound.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

namespace gag::sound {
namespace {

struct Buffer { bool music; LONG asked; };               // asked: by the game
std::mutex g_lock;
std::map<IDirectSoundBuffer*, Buffer> g_buffers;
HMIDIOUT g_midi = nullptr;
float g_music = 1, g_effects = 1;
bool g_behind = false, g_front = true;
IsMusic g_isMusic = nullptr;

HRESULT(WINAPI* g_create)(IDirectSound*, const DSBUFFERDESC*, IDirectSoundBuffer**, IUnknown*) = nullptr;
HRESULT(WINAPI* g_duplicate)(IDirectSound*, IDirectSoundBuffer*, IDirectSoundBuffer**) = nullptr;
ULONG(WINAPI* g_release)(IDirectSoundBuffer*) = nullptr;
HRESULT(WINAPI* g_getVolume)(IDirectSoundBuffer*, LONG*) = nullptr;
HRESULT(WINAPI* g_setVolume)(IDirectSoundBuffer*, LONG) = nullptr;

template <typename F> F system_function(const wchar_t* dll, const char* name) { // by its full path: beside the game there may be another winmm.dll, this one
    wchar_t dir[MAX_PATH] = {};
    GetSystemDirectoryW(dir, MAX_PATH);
    return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryW((std::wstring(dir) + L"\\" + dll).c_str()), name)));
}

bool audible() { return g_front || g_behind; }
LONG heard(const Buffer& b) { return audible() ? std::max<LONG>(DSBVOLUME_MIN, b.asked + gain(b.music ? g_music : g_effects)) : DSBVOLUME_MIN; }

void apply_midi() {
    static const auto real = system_function<decltype(&midiOutSetVolume)>(L"winmm.dll", "midiOutSetVolume");
    const DWORD v = audible() ? static_cast<DWORD>(std::lround(g_music * 0xFFFF)) : 0;
    if (g_midi && real) real(g_midi, v << 16 | v);
}

void apply() {
    for (const auto& [b, is] : g_buffers) g_setVolume(b, heard(is));
    apply_midi();
}

ULONG WINAPI Release(IDirectSoundBuffer* b) {
    const std::lock_guard lock(g_lock);
    const ULONG left = g_release(b);
    if (!left) g_buffers.erase(b);
    return left;
}

HRESULT WINAPI GetVolume(IDirectSoundBuffer* b, LONG* v) {
    const std::lock_guard lock(g_lock);
    const auto it = g_buffers.find(b);
    if (it == g_buffers.end() || !v) return g_getVolume(b, v);
    *v = it->second.asked;
    return DS_OK;
}

HRESULT WINAPI SetVolume(IDirectSoundBuffer* b, LONG v) {
    const std::lock_guard lock(g_lock);
    const auto it = g_buffers.find(b);
    if (it == g_buffers.end() || v < DSBVOLUME_MIN || v > DSBVOLUME_MAX) return g_setVolume(b, v);
    it->second.asked = v;
    return g_setVolume(b, heard(it->second));
}

// The table of functions of an object is one for all of its kind: a second kind, never seen, would be left alone.
template <typename F> bool answer(void* object, size_t index, F& real, F ours) {
    void*& slot = (*static_cast<void***>(object))[index];
    if (slot == reinterpret_cast<void*>(ours)) return true;
    DWORD old = 0;
    if (real || !VirtualProtect(&slot, sizeof(slot), PAGE_READWRITE, &old)) return false;
    real = reinterpret_cast<F>(slot);
    slot = reinterpret_cast<void*>(ours);
    VirtualProtect(&slot, sizeof(slot), old, &old);
    return true;
}

void add(IDirectSoundBuffer* b, const Buffer& is) {
    if (!answer(b, 2, g_release, &Release) || !answer(b, 6, g_getVolume, &GetVolume) || !answer(b, 15, g_setVolume, &SetVolume)) return;
    g_buffers[b] = is;
    g_setVolume(b, heard(is));
}

HRESULT WINAPI CreateSoundBuffer(IDirectSound* ds, const DSBUFFERDESC* asked, IDirectSoundBuffer** out, IUnknown* outer) {
    if (!asked || asked->dwFlags & DSBCAPS_PRIMARYBUFFER) return g_create(ds, asked, out, outer);
    DSBUFFERDESC d{};
    std::memcpy(&d, asked, std::min<size_t>(asked->dwSize, sizeof(d)));
    d.dwFlags |= DSBCAPS_CTRLVOLUME | DSBCAPS_GLOBALFOCUS; // without the second, Windows itself silences it behind other windows
    const HRESULT r = g_create(ds, &d, out, outer);
    if (FAILED(r)) return r;
    const bool music = g_isMusic(asked->dwFlags, asked->dwBufferBytes);
    if (music) RuntimeLogger::instance().logf("Sound: music, %lu bytes, flags 0x%lX", asked->dwBufferBytes, asked->dwFlags);
    const std::lock_guard lock(g_lock);
    add(*out, {music, DSBVOLUME_MAX});
    return r;
}

HRESULT WINAPI DuplicateSoundBuffer(IDirectSound* ds, IDirectSoundBuffer* from, IDirectSoundBuffer** out) {
    const HRESULT r = g_duplicate(ds, from, out);
    const std::lock_guard lock(g_lock);
    if (const auto it = g_buffers.find(from); SUCCEEDED(r) && it != g_buffers.end()) add(*out, Buffer(it->second));
    return r;
}

} // namespace

LONG gain(float volume) { return volume <= 0 ? DSBVOLUME_MIN : std::max<LONG>(DSBVOLUME_MIN, std::lround(2000 * std::log10(std::min(volume, 1.0f)))); }

HRESULT create(GUID* device, IDirectSound** out, IUnknown* outer, IsMusic is_music) {
    static const auto real = system_function<decltype(&DirectSoundCreate)>(L"dsound.dll", "DirectSoundCreate");
    if (!real) return DSERR_NODRIVER;
    const HRESULT r = real(device, out, outer);
    if (FAILED(r) || !is_music) return r;
    const std::lock_guard lock(g_lock);
    g_isMusic = is_music;
    answer(*out, 3, g_create, &CreateSoundBuffer);
    answer(*out, 5, g_duplicate, &DuplicateSoundBuffer);
    return r;
}

void watch_midi(HANDLE stream) {
    const std::lock_guard lock(g_lock);
    g_midi = static_cast<HMIDIOUT>(stream);
    apply_midi();
}

void set(float music, float effects, bool behind) {
    const std::lock_guard lock(g_lock);
    g_music = music;
    g_effects = effects;
    g_behind = behind;
    apply();
}

void set_front(bool front) {
    const std::lock_guard lock(g_lock);
    g_front = front;
    apply();
}

} // namespace gag::sound
