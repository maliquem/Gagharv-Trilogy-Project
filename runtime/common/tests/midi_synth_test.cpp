// Standalone unit test runner for runtime/common/midi_synth.{h,cpp} (zero audio emitted).
#include "midi_synth.h"
#include "runtime_util.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

#include "midi_synth_test.h"

int main(int argc, char** argv) {
    if (argc == 4 && std::strcmp(argv[1], "--render") == 0) {
        const std::wstring sfPath = gag::utf8_to_wstring(argv[2]);
        const std::wstring midPath = gag::utf8_to_wstring(argv[3]);
        std::ifstream f(std::filesystem::path(midPath), std::ios::binary);
        CHECK(f.good());
        std::vector<uint8_t> smf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(!smf.empty());
        std::vector<float> pcm;
        constexpr int kFrames = 96000; // 2.0s at 48 kHz
        CHECK(gag::midi_synth::render_smf_for_test(sfPath, smf.data(), smf.size(), 48000, kFrames, pcm));
        double sumSqL = 0.0, sumSqR = 0.0;
        float peak = 0.0f;
        for (int i = 0; i < kFrames; ++i) {
            const float l = pcm[i * 2], r = pcm[i * 2 + 1];
            CHECK(std::isfinite(l) && std::isfinite(r));
            sumSqL += static_cast<double>(l) * l;
            sumSqR += static_cast<double>(r) * r;
            peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
        }
        const double rmsL = std::sqrt(sumSqL / kFrames);
        const double rmsR = std::sqrt(sumSqR / kFrames);
        std::printf("render ok: sf=%s mid=%s rmsL=%.5f rmsR=%.5f peak=%.5f\n", argv[2], argv[3], rmsL, rmsR, peak);
        CHECK(rmsL > 1e-4 && rmsR > 1e-4);
        return 0;
    }

    gag::check_midi_synth();
    std::puts("midi_synth_test: ok");
    return 0;
}
