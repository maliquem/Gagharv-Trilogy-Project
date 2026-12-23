#include "png_writer.h"

#include "runtime_util.h"

#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <vector>

namespace gag {
namespace {

void push_be32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
}

void write_chunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* data, size_t len) {
    push_be32(out, static_cast<uint32_t>(len));
    const size_t typePos = out.size();
    out.insert(out.end(), reinterpret_cast<const uint8_t*>(type), reinterpret_cast<const uint8_t*>(type) + 4);
    if (len > 0) {
        out.insert(out.end(), data, data + len);
    }
    const uint32_t crc = crc32_bytes(out.data() + typePos, 4u + len);
    push_be32(out, crc);
}

} // namespace

bool save_png(const std::wstring& path, int width, int height, const uint8_t* bgra8) {
    using Microsoft::WRL::ComPtr;
    const std::wstring temp = path + L".tmp";
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    const bool written = [&] {
        ComPtr<IWICImagingFactory> make;
        ComPtr<IWICStream> file;
        ComPtr<IWICBitmapEncoder> png;
        ComPtr<IWICBitmapFrameEncode> frame;
        ComPtr<IWICBitmap> all;
        const UINT w = static_cast<UINT>(width), h = static_cast<UINT>(height);
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&make))) && SUCCEEDED(make->CreateStream(&file)) &&
               SUCCEEDED(file->InitializeFromFilename(temp.c_str(), GENERIC_WRITE)) && SUCCEEDED(make->CreateEncoder(GUID_ContainerFormatPng, nullptr, &png)) &&
               SUCCEEDED(png->Initialize(file.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(png->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
               SUCCEEDED(frame->SetSize(w, h)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
               SUCCEEDED(make->CreateBitmapFromMemory(w, h, GUID_WICPixelFormat32bppBGR, w * 4, w * h * 4, const_cast<BYTE*>(bgra8), &all)) &&
               SUCCEEDED(frame->WriteSource(all.Get(), nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(png->Commit());
    }();
    if (com) CoUninitialize();
    if (written && MoveFileW(temp.c_str(), path.c_str())) return true;
    DeleteFileW(temp.c_str());
    return false;
}

bool write_bgra8_png(const std::string& path, int width, int height, const uint8_t* bgra8) {
    if (path.empty() || width <= 0 || height <= 0 || !bgra8) return false;

    const size_t rowBytes = static_cast<size_t>(width) * 4u;
    const size_t rawSize = (rowBytes + 1u) * static_cast<size_t>(height);

    std::vector<uint8_t> raw;
    raw.reserve(rawSize);
    uint32_t s1 = 1u;
    uint32_t s2 = 0u;
    for (int y = 0; y < height; ++y) {
        raw.push_back(0u);
        s1 %= 65521u;
        s2 = (s2 + s1) % 65521u;
        const uint8_t* src = bgra8 + static_cast<size_t>(y) * rowBytes;
        for (int x = 0; x < width; ++x, src += 4) raw.insert(raw.end(), {src[2], src[1], src[0], src[3]});
        const uint8_t* row = raw.data() + raw.size() - rowBytes;
        for (size_t i = 0; i < rowBytes; ++i) {
            s1 += row[i];
            if (s1 >= 65521u) s1 -= 65521u;
            s2 += s1;
            if (s2 >= 65521u) s2 -= 65521u;
        }
    }

    std::vector<uint8_t> zlib;
    zlib.reserve(raw.size() + (raw.size() / 65535u + 1u) * 5u + 6u);
    zlib.push_back(0x78u);
    zlib.push_back(0x01u);

    size_t offset = 0;
    while (offset < raw.size()) {
        const size_t chunk = std::min<size_t>(65535u, raw.size() - offset);
        const bool isFinal = (offset + chunk) >= raw.size();
        const uint16_t len16 = static_cast<uint16_t>(chunk);
        const uint16_t nlen16 = static_cast<uint16_t>(~len16);
        zlib.push_back(isFinal ? 0x01u : 0x00u);
        zlib.push_back(static_cast<uint8_t>(len16 & 0xFFu));
        zlib.push_back(static_cast<uint8_t>((len16 >> 8) & 0xFFu));
        zlib.push_back(static_cast<uint8_t>(nlen16 & 0xFFu));
        zlib.push_back(static_cast<uint8_t>((nlen16 >> 8) & 0xFFu));
        zlib.insert(
            zlib.end(),
            raw.begin() + static_cast<std::ptrdiff_t>(offset),
            raw.begin() + static_cast<std::ptrdiff_t>(offset + chunk));
        offset += chunk;
    }
    push_be32(zlib, (s2 << 16) | s1);

    static constexpr uint8_t kSig[8] = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    std::vector<uint8_t> png;
    png.reserve(8 + 25 + 12 + zlib.size() + 12);
    png.insert(png.end(), std::begin(kSig), std::end(kSig));

    std::vector<uint8_t> ihdr;
    ihdr.reserve(13);
    push_be32(ihdr, static_cast<uint32_t>(width));
    push_be32(ihdr, static_cast<uint32_t>(height));
    ihdr.push_back(8u);
    ihdr.push_back(6u);
    ihdr.push_back(0u);
    ihdr.push_back(0u);
    ihdr.push_back(0u);
    write_chunk(png, "IHDR", ihdr.data(), ihdr.size());
    write_chunk(png, "IDAT", zlib.data(), zlib.size());
    write_chunk(png, "IEND", nullptr, 0);

    std::ofstream ofs(std::filesystem::path(utf8_to_wstring(path)), std::ios::binary | std::ios::trunc);
    if (!ofs) return false;
    ofs.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return ofs.good();
}

} // namespace gag
