// Checks without a game: colors of an 8-bit picture, transparent copies, the disc in a folder, the settings file
// and the filters of the layers.
#include "config.h"
#include "ddraw_com.h"
#include "disc.h"
#include "presenter.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using namespace gag;

// A made-up frame: scenery only with green, figures only with red and windows only with blue. A color out of its place is a leak.
void check_filters() {
    constexpr int kW = 640, kH = 480;
    std::vector<uint32_t> frame(kW * kH), scenery(kW * kH);
    std::vector<uint8_t> owner(kW * kH);
    for (int y = 0; y < kH; ++y) for (int x = 0; x < kW; ++x) {
        const int i = y * kW + x;
        const uint32_t light = 64 + (x * 37 + y * 91 + x * y * 7) % 160;
        owner[i] = x > 400 && y > 300 ? Presenter::Window : (x / 5 + y / 3) % 7 == 0 || (x * 31 + y * 17) % 53 == 0 ? Presenter::Figure : Presenter::Scenery;
        scenery[i] = 0xFF000000u | light << 8;
        frame[i] = 0xFF000000u | light << (owner[i] == Presenter::Window ? 0 : owner[i] == Presenter::Figure ? 16 : 8);
    }
    for (const auto& [outW, outH] : {std::pair{1920, 1080}, std::pair{2560, 1440}, std::pair{3840, 2160}, std::pair{1001, 777}}) for (const Filter grow : {Filter::Sharp, Filter::Nearest, Filter::Integer}) {
        Config c;
        c.filter = grow;
        Presenter p(c);
        CHECK(p.init(nullptr, outW, outH));
        const auto draw = [&](bool alone) {
            std::vector<uint8_t> out;
            int w = 0, h = 0;
            p.set_owners(owner.data(), kW, alone ? scenery.data() : nullptr);
            p.submit(frame.data(), kW);
            CHECK(p.capture(out, w, h) && w == outW && h == outH);
            return out;
        };
        const std::vector<uint8_t> plain = draw(true);
        const Placement at = p.placement();
        for (int t = 0; t <= static_cast<int>(LayerFilter::Bilinear); ++t) for (int i = 0; i < static_cast<int>(LayerFilter::Bilinear); ++i) for (const bool alone : {true, false}) {
            if (t && i && t != i) continue;              // each one by itself, and both
            c.textures = static_cast<LayerFilter>(t);
            c.interfaceFilter = static_cast<LayerFilter>(i);
            const std::vector<uint8_t> out = draw(alone);
            if (!t && !i) { CHECK(out == plain); continue; }
            size_t changed = 0;
            for (int y = 0; y < outH; ++y) for (int x = 0; x < outW; ++x) {
                const uint8_t* const now = &out[(static_cast<size_t>(y) * outW + x) * 4], * const before = &plain[(static_cast<size_t>(y) * outW + x) * 4];
                const float fx = (x + 0.5f - at.x) / at.w * at.srcW, fy = (y + 0.5f - at.y) / at.h * kH;
                const bool out_of = fx < 0 || fy < 0 || fx >= kW || fy >= kH;
                if (!out_of && (std::abs(fx - std::round(fx)) < 0.01f || std::abs(fy - std::round(fy)) < 0.01f)) continue; // right between two points
                const int who = out_of ? Presenter::Figure : owner[static_cast<int>(fy) * kW + static_cast<int>(fx)];
                const bool filtered = (who == Presenter::Scenery && t) || (who == Presenter::Window && i);
                CHECK(now[3] == 255);
                if (!filtered) CHECK(std::memcmp(now, before, 4) == 0);
                else if (who == Presenter::Scenery) CHECK(now[0] == 0 && now[2] == 0 && now[1] > 0);
                else CHECK(now[1] == 0 && now[2] == 0 && now[0] > 0);
                changed += filtered && std::memcmp(now, before, 4) != 0;
            }
            CHECK(changed > 1000 || (t <= 2 && i <= 2) || at.h == kH); // the filter does something; at the size of the game there is nothing to do
        }
        c.crt = Crt::Aperture;                           // the old TV draws the whole picture: no filter of a layer with it
        const std::vector<uint8_t> tube = draw(true);
        c.textures = c.interfaceFilter = LayerFilter::Same;
        CHECK(draw(true) == tube);
    }
}

int main() {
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
    c.textures = LayerFilter::Bilinear;
    c.interfaceFilter = LayerFilter::Fsr;
    CHECK(parse_config(config_text(c)).textures == c.textures && parse_config(config_text(c)).interfaceFilter == c.interfaceFilter);
    CHECK(parse_config("interface_filter=bilinear").interfaceFilter == LayerFilter::Same && parse_config("").textures == LayerFilter::Same);
    check_filters();
    std::puts("ok");
}
