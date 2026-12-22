// Checks without a game: colors of an 8-bit picture, transparent copies, the disc in a folder and the settings file.
#include "config.h"
#include "ddraw_com.h"
#include "disc.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

int main() {
    using namespace gag;
    std::vector<uint32_t> shown;
    int frames = 0;
    DirectDrawCallbacks cb;
    cb.onPresentFrame = [&](const uint32_t* p, int w, int h) { shown.assign(p, p + w * h); ++frames; };
    IDirectDraw* dd = nullptr;
    CHECK(SUCCEEDED(create_ddraw_proxy(cb, reinterpret_cast<void**>(&dd))));
    dd->SetDisplayMode(640, 480, 8);
    DDSURFACEDESC d{};
    d.dwSize = sizeof(d);
    d.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    d.dwBackBufferCount = 1;
    IDirectDrawSurface *front = nullptr, *back = nullptr, *extra = nullptr;
    CHECK(SUCCEEDED(dd->CreateSurface(&d, &front, nullptr)));
    DDSCAPS caps{DDSCAPS_BACKBUFFER};
    CHECK(SUCCEEDED(front->GetAttachedSurface(&caps, &back)));
    PALETTEENTRY colors[256]{};
    colors[7] = {10, 20, 30, 0};
    colors[9] = {200, 100, 50, 0};
    IDirectDrawPalette* palette = nullptr;
    CHECK(SUCCEEDED(dd->CreatePalette(DDPCAPS_8BIT, colors, &palette, nullptr)));
    front->SetPalette(palette);

    DDBLTFX fx{};
    fx.dwSize = sizeof(fx);
    fx.dwFillColor = 7;
    back->Blt(nullptr, nullptr, nullptr, DDBLT_COLORFILL, &fx);
    front->Blt(nullptr, back, nullptr, 0, nullptr);
    CHECK(shown.size() == 640 * 480 && shown[0] == 0xFF0A141E && shown.back() == 0xFF0A141E);

    DDSURFACEDESC e{};
    e.dwSize = sizeof(e);
    e.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    e.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    e.dwWidth = 3;
    e.dwHeight = 1;
    CHECK(SUCCEEDED(dd->CreateSurface(&e, &extra, nullptr)));
    CHECK(SUCCEEDED(extra->Lock(nullptr, &e, 0, nullptr)) && e.ddpfPixelFormat.dwRGBBitCount == 8 && e.lPitch == 4);
    std::memcpy(e.lpSurface, "\xFF\x09\xFF", 3);
    extra->Unlock(nullptr);
    DDCOLORKEY key{0xFF, 0xFF};
    extra->SetColorKey(DDCKEY_SRCBLT, &key);
    front->BltFast(638, 479, extra, nullptr, DDBLTFAST_SRCCOLORKEY); // only two columns fit
    CHECK(shown[640 * 479 + 638] == 0xFF0A141E && shown[640 * 479 + 639] == 0xFFC86432);

    const int before = frames;
    colors[7] = {1, 2, 3, 0};
    palette->SetEntries(0, 7, 1, &colors[7]); // a fade shows without drawing
    CHECK(frames == before + 1 && shown[0] == 0xFF010203);
    void* three = nullptr;
    CHECK(SUCCEEDED(front->QueryInterface({0xDA044E00, 0x69B2, 0x11D0, {0xA1, 0xD5, 0, 0xAA, 0, 0xB8, 0xDF, 0xBB}}, &three)));

    CHECK(!disc::letter());
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring folder = std::wstring(temp) + L"gag_self_test";
    CreateDirectoryW(folder.c_str(), nullptr);
    disc::mount(folder, "ED3_DVD", L"file.dat");
    CHECK(!disc::letter()); // the file is missing: no disc
    CloseHandle(CreateFileW((folder + L"\\file.dat").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr));
    disc::mount(folder, "ED3_DVD", L"file.dat");
    const std::string root = std::string(1, disc::letter()) + ":\\";
    char label[15] = {};
    CHECK(disc::letter() && disc::DriveType(root.c_str()) == DRIVE_CDROM);
    CHECK(disc::VolumeInformation(root.c_str(), label, sizeof(label), nullptr, nullptr, nullptr, nullptr, 0) && std::strcmp(label, "ED3_DVD") == 0);
    CHECK(disc::Attributes((root + "file.dat").c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(disc::OpenFile((root + "file.dat").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr) == INVALID_HANDLE_VALUE);
    CHECK(disc::real_path("C:\\x.dat") == L"C:\\x.dat");
    DeleteFileW((folder + L"\\file.dat").c_str());
    RemoveDirectoryW(folder.c_str());

    Config c;
    c.discFolder = "D:\\Discs\\ED3";
    CHECK(parse_config(config_text(c)).discFolder == c.discFolder && parse_config("").discFolder.empty());
    std::puts("ok");
}
