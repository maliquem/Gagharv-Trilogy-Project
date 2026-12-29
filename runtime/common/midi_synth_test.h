#pragma once

#include "midi_synth.h"

#include <windows.h>
#include <mmsystem.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef GAG_MIDI_TEST_CHECK
#define GAG_MIDI_TEST_CHECK(x) do { if (!(x)) { std::printf("FAILED midi_synth_test line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
#endif

namespace gag {

namespace midi_synth_test_detail {

inline void push_u16(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

inline void push_u32(std::vector<uint8_t>& b, uint32_t v) {
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

inline void push_be16(std::vector<uint8_t>& b, uint16_t v) {
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
}

inline void push_be32(std::vector<uint8_t>& b, uint32_t v) {
    b.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    b.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    b.push_back(static_cast<uint8_t>(v & 0xFFu));
}

inline void push_fourcc(std::vector<uint8_t>& b, const char id[4]) {
    b.insert(b.end(), id, id + 4);
}

inline std::vector<uint8_t> make_chunk(const char id[4], const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> c;
    push_fourcc(c, id);
    push_u32(c, static_cast<uint32_t>(payload.size()));
    c.insert(c.end(), payload.begin(), payload.end());
    if (payload.size() & 1u) c.push_back(0);
    return c;
}

inline std::vector<uint8_t> make_list(const char listType[4], const std::vector<uint8_t>& body) {
    std::vector<uint8_t> payload;
    push_fourcc(payload, listType);
    payload.insert(payload.end(), body.begin(), body.end());
    return make_chunk("LIST", payload);
}

inline void push_fixed_str(std::vector<uint8_t>& b, const char* s, size_t n) {
    const size_t len = std::min(std::strlen(s), n);
    b.insert(b.end(), s, s + len);
    b.insert(b.end(), n - len, 0);
}

// Synthesizes a valid SoundFont 2.01 (.sf2) file with a looping sine wave sample mapped to Bank 0 / Preset 0.
inline bool write_minimal_sf2(const std::wstring& path, double freqHz) {
    constexpr uint32_t kSr = 44100;
    constexpr uint32_t kLoopLen = 4410; // 0.1s exact 44 cycles at 440 Hz
    constexpr uint32_t kPad = 46;

    // INFO list
    std::vector<uint8_t> ifil;
    push_u16(ifil, 2);
    push_u16(ifil, 1);
    std::vector<uint8_t> isng{'E', 'M', 'U', '8', '0', '0', '0', 0};
    std::vector<uint8_t> inam{'T', 'e', 's', 't', 'S', 'i', 'n', 'e', 0, 0};
    std::vector<uint8_t> infoBody;
    for (const auto& ch : {make_chunk("ifil", ifil), make_chunk("isng", isng), make_chunk("INAM", inam)}) {
        infoBody.insert(infoBody.end(), ch.begin(), ch.end());
    }
    const auto infoList = make_list("INFO", infoBody);

    // sdta list (16-bit PCM sine wave)
    std::vector<uint8_t> smpl;
    smpl.reserve((kLoopLen + kPad) * 2);
    for (uint32_t i = 0; i < kLoopLen; ++i) {
        const double ph = 2.0 * 3.14159265358979323846 * freqHz * static_cast<double>(i) / static_cast<double>(kSr);
        const auto s = static_cast<int16_t>(std::lround(std::sin(ph) * 24000.0));
        push_u16(smpl, static_cast<uint16_t>(s));
    }
    for (uint32_t i = 0; i < kPad; ++i) push_u16(smpl, 0);
    const auto sdtaList = make_list("sdta", make_chunk("smpl", smpl));

    // pdta subchunks
    std::vector<uint8_t> phdr;
    push_fixed_str(phdr, "TestPiano", 20);
    push_u16(phdr, 0); push_u16(phdr, 0); push_u16(phdr, 0);
    push_u32(phdr, 0); push_u32(phdr, 0); push_u32(phdr, 0);
    push_fixed_str(phdr, "EOP", 20);
    push_u16(phdr, 0); push_u16(phdr, 0); push_u16(phdr, 1);
    push_u32(phdr, 0); push_u32(phdr, 0); push_u32(phdr, 0);

    std::vector<uint8_t> pbag;
    push_u16(pbag, 0); push_u16(pbag, 0);
    push_u16(pbag, 1); push_u16(pbag, 0);

    std::vector<uint8_t> pmod(10, 0);

    std::vector<uint8_t> pgen;
    push_u16(pgen, 41); push_u16(pgen, 0); // instrument = 0
    push_u16(pgen, 0); push_u16(pgen, 0);  // terminal

    std::vector<uint8_t> inst;
    push_fixed_str(inst, "SineInst", 20); push_u16(inst, 0);
    push_fixed_str(inst, "EOI", 20); push_u16(inst, 1);

    std::vector<uint8_t> ibag;
    push_u16(ibag, 0); push_u16(ibag, 0);
    push_u16(ibag, 3); push_u16(ibag, 0);

    std::vector<uint8_t> imod(10, 0);

    std::vector<uint8_t> igen;
    push_u16(igen, 38); push_u16(igen, static_cast<uint16_t>(-1200)); // releaseVolEnv (~0.5s)
    push_u16(igen, 54); push_u16(igen, 1);                             // sampleModes = continuous loop
    push_u16(igen, 53); push_u16(igen, 0);                             // sampleID = 0 (must be last in zone)
    push_u16(igen, 0); push_u16(igen, 0);                              // terminal

    std::vector<uint8_t> shdr;
    push_fixed_str(shdr, "Sine440", 20);
    push_u32(shdr, 0);           // start
    push_u32(shdr, kLoopLen);    // end
    push_u32(shdr, 0);           // startLoop
    push_u32(shdr, kLoopLen);    // endLoop
    push_u32(shdr, kSr);         // sampleRate
    shdr.push_back(69);          // originalPitch = A4
    shdr.push_back(0);           // pitchCorrection
    push_u16(shdr, 0);           // sampleLink
    push_u16(shdr, 1);           // monoSample
    push_fixed_str(shdr, "EOS", 20);
    shdr.insert(shdr.end(), 26, 0);

    std::vector<uint8_t> pdtaBody;
    for (const auto& ch : {
             make_chunk("phdr", phdr), make_chunk("pbag", pbag), make_chunk("pmod", pmod), make_chunk("pgen", pgen),
             make_chunk("inst", inst), make_chunk("ibag", ibag), make_chunk("imod", imod), make_chunk("igen", igen),
             make_chunk("shdr", shdr)}) {
        pdtaBody.insert(pdtaBody.end(), ch.begin(), ch.end());
    }
    const auto pdtaList = make_list("pdta", pdtaBody);

    std::vector<uint8_t> riffBody;
    push_fourcc(riffBody, "sfbk");
    riffBody.insert(riffBody.end(), infoList.begin(), infoList.end());
    riffBody.insert(riffBody.end(), sdtaList.begin(), sdtaList.end());
    riffBody.insert(riffBody.end(), pdtaList.begin(), pdtaList.end());
    const auto riff = make_chunk("RIFF", riffBody);

    std::ofstream out(std::filesystem::path(path), std::ios::binary);
    out.write(reinterpret_cast<const char*>(riff.data()), static_cast<std::streamsize>(riff.size()));
    return out.good();
}

// Builds a standard Type-1 SMF with Tempo, GM Reset SysEx, Program Change, CC#7/91/93, A-major chord, and Note Off.
inline std::vector<uint8_t> build_test_smf() {
    std::vector<uint8_t> trk;
    // Delta 0: Tempo 120 BPM (500000 us/quarter = 0x07A120)
    trk.insert(trk.end(), {0x00, 0xFF, 0x51, 0x03, 0x07, 0xA1, 0x20});
    // Delta 0: GM System On SysEx (F0 05 7E 7F 09 01 F7)
    trk.insert(trk.end(), {0x00, 0xF0, 0x05, 0x7E, 0x7F, 0x09, 0x01, 0xF7});
    // Delta 0: Program 0, CC7=110, CC91=64 (reverb), CC93=40 (chorus)
    trk.insert(trk.end(), {0x00, 0xC0, 0x00});
    trk.insert(trk.end(), {0x00, 0xB0, 0x07, 110});
    trk.insert(trk.end(), {0x00, 0xB0, 0x5B, 64});
    trk.insert(trk.end(), {0x00, 0xB0, 0x5D, 40});
    // Delta 0: A4 (69), C#5 (73), E5 (76) Note On
    trk.insert(trk.end(), {0x00, 0x90, 69, 110});
    trk.insert(trk.end(), {0x00, 0x90, 73, 100});
    trk.insert(trk.end(), {0x00, 0x90, 76, 100});
    // Delta 480 (0.5s at 480 PPQN, 120 BPM): VLQ = 0x83 0x60 -> Note Off
    trk.insert(trk.end(), {0x83, 0x60, 0x80, 69, 0});
    trk.insert(trk.end(), {0x00, 0x80, 73, 0});
    trk.insert(trk.end(), {0x00, 0x80, 76, 0});
    // Delta 480 (0.5s release tail): End of Track
    trk.insert(trk.end(), {0x83, 0x60, 0xFF, 0x2F, 0x00});

    std::vector<uint8_t> smf;
    push_fourcc(smf, "MThd");
    push_be32(smf, 6);
    push_be16(smf, 1);   // Type 1
    push_be16(smf, 1);   // 1 track
    push_be16(smf, 480); // 480 PPQN
    push_fourcc(smf, "MTrk");
    push_be32(smf, static_cast<uint32_t>(trk.size()));
    smf.insert(smf.end(), trk.begin(), trk.end());
    return smf;
}

struct StreamCbCounts {
    std::atomic<int> openCount{0};
    std::atomic<int> doneCount{0};
    std::atomic<int> closeCount{0};
};

inline void CALLBACK test_stream_cb(HMIDIOUT, UINT msg, DWORD_PTR inst, DWORD_PTR, DWORD_PTR) {
    auto* c = reinterpret_cast<StreamCbCounts*>(inst);
    if (!c) return;
    if (msg == MOM_OPEN) ++c->openCount;
    else if (msg == MOM_DONE) ++c->doneCount;
    else if (msg == MOM_CLOSE) ++c->closeCount;
}

} // namespace midi_synth_test_detail

inline void check_midi_synth() {
    namespace fs = std::filesystem;
    const std::wstring root = (fs::temp_directory_path() / L"gag_midi_synth_test").wstring();
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);

    // 1. Directory creation + sorted .sf2/.sf3/.dls listing.
    const std::wstring sfDir = midi_synth::soundfont_dir(root);
    GAG_MIDI_TEST_CHECK(fs::is_directory(sfDir));
    const std::wstring sfA = sfDir + L"\\Alpha.sf2";
    const std::wstring sfB = sfDir + L"\\beta.sf2";
    GAG_MIDI_TEST_CHECK(midi_synth_test_detail::write_minimal_sf2(sfA, 440.0));
    GAG_MIDI_TEST_CHECK(midi_synth_test_detail::write_minimal_sf2(sfB, 523.25));
    { std::ofstream(fs::path(sfDir + L"\\gamma.sf3")) << "dummy"; }
    { std::ofstream(fs::path(sfDir + L"\\delta.dls")) << "dummy"; }
    { std::ofstream(fs::path(sfDir + L"\\readme.txt")) << "ignore"; }

    const auto listed = midi_synth::list_soundfonts(root);
    GAG_MIDI_TEST_CHECK(listed.size() == 4);
    GAG_MIDI_TEST_CHECK(listed[0] == L"Alpha.sf2" && listed[1] == L"beta.sf2" && listed[2] == L"delta.dls" && listed[3] == L"gamma.sf3");

    // 2. Offline SMF + FluidSynth 2.6.4 synthesis check (zero audio device opened!).
    const auto smf = midi_synth_test_detail::build_test_smf();
    std::vector<float> pcm;
    constexpr int kSr = 48000;
    constexpr int kFrames = 36000; // 0.75s (0.5s chord + 0.25s reverb/release tail)
    GAG_MIDI_TEST_CHECK(midi_synth::render_smf_for_test(sfA, smf.data(), smf.size(), kSr, kFrames, pcm));
    GAG_MIDI_TEST_CHECK(pcm.size() == static_cast<size_t>(kFrames) * 2);

    double energyL = 0.0, energyR = 0.0, tailEnergy = 0.0;
    for (int i = 0; i < kFrames; ++i) {
        const float l = pcm[i * 2], r = pcm[i * 2 + 1];
        GAG_MIDI_TEST_CHECK(std::isfinite(l) && std::isfinite(r));
        if (i < 24000) {
            energyL += static_cast<double>(l) * l;
            energyR += static_cast<double>(r) * r;
        } else {
            tailEnergy += static_cast<double>(l) * l + static_cast<double>(r) * r;
        }
    }
    const double rmsL = std::sqrt(energyL / 24000.0);
    const double rmsR = std::sqrt(energyR / 24000.0);
    GAG_MIDI_TEST_CHECK(rmsL > 0.01 && rmsR > 0.01); // strong stereo synthesized audio
    GAG_MIDI_TEST_CHECK(tailEnergy > 1e-6);          // reverb / release tail present after Note Off

    // 3. Deferred DllMain-safe init() + explicit start_runtime() + async non-blocking SoundFont switching.
    const std::wstring lazyRoot = (fs::temp_directory_path() / L"gag_midi_lazy_init_test").wstring();
    fs::remove_all(lazyRoot, ec);
    fs::create_directories(lazyRoot, ec);
    midi_synth::init(lazyRoot, true);
    // DllMain-safe init() MUST NOT start threads or touch the filesystem!
    GAG_MIDI_TEST_CHECK(!midi_synth::is_runtime_started_for_tests());
    GAG_MIDI_TEST_CHECK(!fs::exists(lazyRoot + L"\\Soundfont"));
    midi_synth::start_runtime();
    GAG_MIDI_TEST_CHECK(midi_synth::is_runtime_started_for_tests());
    // Audio thread MUST stay dormant (zero WASAPI / COM / threads) when SoundFont is empty!
    GAG_MIDI_TEST_CHECK(!midi_synth::is_audio_thread_started_for_tests());
    GAG_MIDI_TEST_CHECK(fs::is_directory(lazyRoot + L"\\Soundfont"));
    midi_synth::shutdown();
    GAG_MIDI_TEST_CHECK(!midi_synth::is_runtime_started_for_tests());
    fs::remove_all(lazyRoot, ec);

    // 4. Pure WinMM midiStream CC#7 volume & mute scaling regression check (Must #7).
    {
        // 3 MIDIEVENTs: CC#7=100 on ch 2, NoteOn on ch 2 (must be untouched), CC#7=80 on ch 5.
        uint32_t rawEv[9] = {
            0, 0, (DWORD(MEVT_SHORTMSG) << 24) | 0x006407B2u,
            10, 0, (DWORD(MEVT_SHORTMSG) << 24) | 0x007F3C92u,
            20, 0, (DWORD(MEVT_SHORTMSG) << 24) | 0x005007B5u,
        };
        const std::vector<uint8_t> origBytes(reinterpret_cast<const uint8_t*>(rawEv),
                                             reinterpret_cast<const uint8_t*>(rawEv) + sizeof(rawEv));
        std::array<uint8_t, 16> rawCc7{};
        rawCc7.fill(100);
        std::vector<uint8_t> scaled;

        // 0.25 music volume -> sqrt(0.25) = 0.5 -> CC#7 halved (100 -> 50, 80 -> 40); NoteOn untouched.
        midi_synth::scale_midi_stream_events(origBytes.data(), origBytes.size(), 0.25f, false, rawCc7, scaled);
        GAG_MIDI_TEST_CHECK(rawCc7[2] == 100 && rawCc7[5] == 80);
        uint32_t outEv[9]{};
        std::memcpy(outEv, scaled.data(), sizeof(outEv));
        GAG_MIDI_TEST_CHECK(((outEv[2] >> 16) & 0xFFu) == 50u);
        GAG_MIDI_TEST_CHECK(outEv[5] == rawEv[5]);
        GAG_MIDI_TEST_CHECK(((outEv[8] >> 16) & 0xFFu) == 40u);

        // Background mute -> CC#7 becomes 0 while rawCc7 still preserves song's raw values.
        midi_synth::scale_midi_stream_events(origBytes.data(), origBytes.size(), 1.0f, true, rawCc7, scaled);
        std::memcpy(outEv, scaled.data(), sizeof(outEv));
        GAG_MIDI_TEST_CHECK(((outEv[2] >> 16) & 0xFFu) == 0u && ((outEv[8] >> 16) & 0xFFu) == 0u);
        GAG_MIDI_TEST_CHECK(rawCc7[2] == 100 && rawCc7[5] == 80);
        // Original buffer untouched.
        GAG_MIDI_TEST_CHECK(std::memcmp(rawEv, origBytes.data(), sizeof(rawEv)) == 0);
    }

    // 5. Headless MCI + midiStream* + non-blocking live hot-switch lifecycle (100% muted, zero OS audio opened).
    const std::wstring midPath = root + L"\\test_track.mid";
    {
        std::ofstream mf(fs::path(midPath), std::ios::binary);
        mf.write(reinterpret_cast<const char*>(smf.data()), static_cast<std::streamsize>(smf.size()));
    }

    midi_synth::init(root, true);
    GAG_MIDI_TEST_CHECK(!midi_synth::is_runtime_started_for_tests());
    GAG_MIDI_TEST_CHECK(!midi_synth::is_active() && midi_synth::active_soundfont().empty());
    GAG_MIDI_TEST_CHECK(midi_synth::set_soundfont(L"Alpha.sf2"));
    GAG_MIDI_TEST_CHECK(midi_synth::wait_soundfont_for_tests());
    GAG_MIDI_TEST_CHECK(midi_synth::is_active() && midi_synth::active_soundfont() == L"Alpha.sf2");
    midi_synth::set_volume(0.75f);
    midi_synth::set_muted(false);

    // MCI lifecycle matching ED3/ED4/ED5
    std::string midPathA(midPath.begin(), midPath.end());
    MCI_OPEN_PARMSA openP{};
    openP.lpstrDeviceType = reinterpret_cast<LPCSTR>(static_cast<uintptr_t>(MCI_DEVTYPE_SEQUENCER));
    openP.lpstrElementName = midPathA.c_str();
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(0, MCI_OPEN, MCI_OPEN_TYPE | MCI_OPEN_TYPE_ID | MCI_OPEN_ELEMENT | MCI_WAIT,
                                                       reinterpret_cast<DWORD_PTR>(&openP)) == 0);
    const MCIDEVICEID devId = openP.wDeviceID;
    GAG_MIDI_TEST_CHECK(devId >= 0x7A00 && devId <= 0xFFFF); // 16-bit WORD safe for ED3/ED5

    MCI_SET_PARMS setP{};
    setP.dwTimeFormat = MCI_FORMAT_MILLISECONDS;
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_SET, MCI_SET_TIME_FORMAT, reinterpret_cast<DWORD_PTR>(&setP)) == 0);

    MCI_STATUS_PARMS statP{};
    statP.dwItem = MCI_STATUS_LENGTH;
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_STATUS, MCI_STATUS_ITEM, reinterpret_cast<DWORD_PTR>(&statP)) == 0);
    GAG_MIDI_TEST_CHECK(statP.dwReturn >= 900 && statP.dwReturn <= 1100); // 1.0s song

    MCI_GENERIC_PARMS seekP{};
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_SEEK, MCI_SEEK_TO_START | MCI_WAIT, reinterpret_cast<DWORD_PTR>(&seekP)) == 0);

    MCI_PLAY_PARMS playP{};
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_PLAY, 0, reinterpret_cast<DWORD_PTR>(&playP)) == 0);
    Sleep(80);
    statP.dwItem = MCI_STATUS_POSITION;
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_STATUS, MCI_STATUS_ITEM, reinterpret_cast<DWORD_PTR>(&statP)) == 0);
    GAG_MIDI_TEST_CHECK(statP.dwReturn > 0); // real-time playback position advanced

    // Live non-blocking hot-switch mid-playback: rapid Alpha -> beta -> Alpha -> beta tests stale generation cancellation!
    GAG_MIDI_TEST_CHECK(midi_synth::set_soundfont(L"beta.sf2"));
    GAG_MIDI_TEST_CHECK(midi_synth::set_soundfont(L"Alpha.sf2"));
    GAG_MIDI_TEST_CHECK(midi_synth::set_soundfont(L"beta.sf2"));
    GAG_MIDI_TEST_CHECK(midi_synth::wait_soundfont_for_tests());
    GAG_MIDI_TEST_CHECK(midi_synth::is_active() && midi_synth::active_soundfont() == L"beta.sf2");
    statP.dwItem = MCI_STATUS_MODE;
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_STATUS, MCI_STATUS_ITEM, reinterpret_cast<DWORD_PTR>(&statP)) == 0);
    GAG_MIDI_TEST_CHECK(statP.dwReturn == MCI_MODE_PLAY);

    // Pause / Resume / Stop / Close
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_PAUSE, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&seekP)) == 0);
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_STATUS, MCI_STATUS_ITEM, reinterpret_cast<DWORD_PTR>(&statP)) == 0 && statP.dwReturn == MCI_MODE_PAUSE);
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_RESUME, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&seekP)) == 0);
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_STATUS, MCI_STATUS_ITEM, reinterpret_cast<DWORD_PTR>(&statP)) == 0 && statP.dwReturn == MCI_MODE_PLAY);
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_STOP, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&seekP)) == 0);
    GAG_MIDI_TEST_CHECK(midi_synth::mci_send_command_a(devId, MCI_CLOSE, MCI_WAIT, reinterpret_cast<DWORD_PTR>(&seekP)) == 0);

    // 4. ED5 midiStream* lifecycle + async MOM_DONE callback verification.
    midi_synth_test_detail::StreamCbCounts cbCounts;
    HMIDISTRM hStrm = nullptr;
    UINT uDev = MIDI_MAPPER;
    GAG_MIDI_TEST_CHECK(midi_synth::midi_stream_open(&hStrm, &uDev, 1,
                                                     reinterpret_cast<DWORD_PTR>(&midi_synth_test_detail::test_stream_cb),
                                                     reinterpret_cast<DWORD_PTR>(&cbCounts), CALLBACK_FUNCTION) == MMSYSERR_NOERROR);
    GAG_MIDI_TEST_CHECK(hStrm != nullptr);

    MIDIPROPTIMEDIV propTd{sizeof(MIDIPROPTIMEDIV), 480};
    GAG_MIDI_TEST_CHECK(midi_synth::midi_stream_property(hStrm, reinterpret_cast<LPBYTE>(&propTd), MIDIPROP_SET | MIDIPROP_TIMEDIV) == MMSYSERR_NOERROR);

    // 2 short events: delta 0 Note On, delta 24 (~25ms) Note Off
    uint32_t evBuf[6] = {
        0, 0, (DWORD(MEVT_SHORTMSG) << 24) | 0x00644590u,
        24, 0, (DWORD(MEVT_SHORTMSG) << 24) | 0x00004580u,
    };
    MIDIHDR hdr{};
    hdr.lpData = reinterpret_cast<LPSTR>(evBuf);
    hdr.dwBufferLength = sizeof(evBuf);
    hdr.dwBytesRecorded = sizeof(evBuf);
    GAG_MIDI_TEST_CHECK(midi_synth::midi_out_prepare_header(reinterpret_cast<HMIDIOUT>(hStrm), &hdr, sizeof(hdr)) == MMSYSERR_NOERROR);
    GAG_MIDI_TEST_CHECK(midi_synth::midi_stream_out(hStrm, &hdr, sizeof(hdr)) == MMSYSERR_NOERROR);
    GAG_MIDI_TEST_CHECK(midi_synth::midi_stream_restart(hStrm) == MMSYSERR_NOERROR);
    GAG_MIDI_TEST_CHECK(midi_synth::midi_out_short_msg(reinterpret_cast<HMIDIOUT>(hStrm), 0x005007B0u) == MMSYSERR_NOERROR); // CC#7 fade

    for (int wait = 0; wait < 100 && cbCounts.doneCount.load() == 0; ++wait) Sleep(10);
    GAG_MIDI_TEST_CHECK(cbCounts.openCount.load() == 1 && cbCounts.doneCount.load() == 1);
    GAG_MIDI_TEST_CHECK((hdr.dwFlags & MHDR_DONE) != 0);

    GAG_MIDI_TEST_CHECK(midi_synth::midi_stream_stop(hStrm) == MMSYSERR_NOERROR);
    GAG_MIDI_TEST_CHECK(midi_synth::midi_out_unprepare_header(reinterpret_cast<HMIDIOUT>(hStrm), &hdr, sizeof(hdr)) == MMSYSERR_NOERROR);
    GAG_MIDI_TEST_CHECK(midi_synth::midi_stream_close(hStrm) == MMSYSERR_NOERROR);
    for (int wait = 0; wait < 50 && cbCounts.closeCount.load() == 0; ++wait) Sleep(10);
    GAG_MIDI_TEST_CHECK(cbCounts.closeCount.load() == 1);

    // Switch back to Windows MIDI (Default) & clean shutdown.
    GAG_MIDI_TEST_CHECK(midi_synth::set_soundfont(L""));
    GAG_MIDI_TEST_CHECK(!midi_synth::is_active() && midi_synth::active_soundfont().empty());
    midi_synth::shutdown();

    // 6. Wave 5 deadlock regression: exact ED3 (0x401F83) / ED5 (0x4048F3) headless=0 silent midiStreamOpen+Close probe!
    // Plays ZERO notes (100% silent), verifies audio thread stays dormant and real WinMM MOM_OPEN never deadlocks e.mu!
    {
        midi_synth::init(root, false);
        midi_synth::start_runtime();
        GAG_MIDI_TEST_CHECK(midi_synth::set_soundfont(L""));
        GAG_MIDI_TEST_CHECK(!midi_synth::is_audio_thread_started_for_tests());
        midi_synth::set_muted(true);
        midi_synth::set_volume(0.0f);

        midi_synth_test_detail::StreamCbCounts probeCb;
        HMIDISTRM probeH = nullptr;
        UINT probeDev = MIDI_MAPPER;
        const MMRESULT openRes = midi_synth::midi_stream_open(
            &probeH, &probeDev, 1,
            reinterpret_cast<DWORD_PTR>(&midi_synth_test_detail::test_stream_cb),
            reinterpret_cast<DWORD_PTR>(&probeCb), CALLBACK_FUNCTION);
        // On a PC with a MIDI device, openRes == MMSYSERR_NOERROR; on a headless VM without MIDI, MMSYSERR_NODRIVER is fine.
        // Either way, it MUST return immediately without deadlocking on WinMM's synchronous MOM_OPEN callback!
        if (openRes == MMSYSERR_NOERROR && probeH) {
            midi_synth::set_volume(0.0f);
            midi_synth::set_muted(true);
            GAG_MIDI_TEST_CHECK(midi_synth::midi_stream_close(probeH) == MMSYSERR_NOERROR);
        }
        GAG_MIDI_TEST_CHECK(!midi_synth::is_audio_thread_started_for_tests());
        midi_synth::shutdown();
        // Verify CallbackPump::push() after shutdown() NEVER resurrects the worker thread (Wave 5 Must #1).
        GAG_MIDI_TEST_CHECK(!midi_synth::is_callback_worker_running_for_tests());
        midi_synth::push_noop_callback_for_tests();
        GAG_MIDI_TEST_CHECK(!midi_synth::is_callback_worker_running_for_tests());
    }

    fs::remove_all(root, ec);
}

} // namespace gag
