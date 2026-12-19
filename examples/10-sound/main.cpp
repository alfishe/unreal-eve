// unreal-eve - example 10: the chip's sound.
//
// The FT812 has two sound sources, mixed into one mono output at 48 kHz:
//   - sound effects (REG_SOUND, REG_PLAY): built-in instruments, percussion, tones; their
//     data lies in the ROM image, so they need it;
//   - sample playback (REG_PLAYBACK_*): 8-bit linear, u-law or IMA ADPCM data in RAM_G.
// The library makes every output sample as time advances; EveSetAudioOutput gives it a
// buffer to keep them in and EveReadAudio takes them out, here once per frame, as a host
// that feeds a sound card would. The program plays a short tune on the piano, a percussion
// hit, then a tone generated into RAM_G, waits for each one's interrupt (INT_SOUND,
// INT_PLAYBACK) and writes everything it heard to sound.wav.
#include "ft812.h"
#include "host.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <vector>

using namespace ft812;

namespace
{

constexpr uint32_t REG_VOL_PB = 0x302080;
constexpr uint32_t REG_VOL_SOUND = 0x302084;
constexpr uint32_t REG_SOUND = 0x302088;
constexpr uint32_t REG_PLAY = 0x30208C;
constexpr uint32_t REG_PLAYBACK_START = 0x3020B4;
constexpr uint32_t REG_PLAYBACK_LENGTH = 0x3020B8;
constexpr uint32_t REG_PLAYBACK_READPTR = 0x3020BC;
constexpr uint32_t REG_PLAYBACK_FREQ = 0x3020C0;
constexpr uint32_t REG_PLAYBACK_FORMAT = 0x3020C4;
constexpr uint32_t REG_PLAYBACK_LOOP = 0x3020C8;
constexpr uint32_t REG_PLAYBACK_PLAY = 0x3020CC;

constexpr uint8_t kPiano = 0x46, kCowbell = 0x52;   // REG_SOUND effects (datasheet table)
constexpr uint8_t kNotes[] = {60, 64, 67, 72};       // MIDI notes: C E G C
constexpr uint32_t kNoteFrames = 12;                 // the next note after this many frames
constexpr uint8_t kVolume = 0xC0;

constexpr uint32_t kSampleRate = EVE_AUDIO_SAMPLE_RATE;
constexpr uint32_t kSeconds = 4;                     // the buffer holds this much
constexpr uint32_t kToneAddress = 0x10000;           // RAM_G
constexpr uint32_t kToneRate = 11025;                // Hz of the data
constexpr uint32_t kToneLength = kToneRate / 2;      // half a second
constexpr double kToneHz = 440.0;
constexpr double kPi = 3.14159265358979323846;
constexpr double kToneAmplitude = 100.0;             // of 127
constexpr uint8_t kFormatLinear = 0;
constexpr uint32_t kMaxFrames = 600;                 // ten seconds: something is off beyond

// Run one frame, then move the samples it made into `out`.
void Frame(example::Host& host, std::vector<int16_t>& out)
{
    host.NextFrame();
    int16_t chunk[4096];
    size_t got = 0;
    while ((got = EveReadAudio(host.chip(), chunk, sizeof(chunk) / sizeof(chunk[0]))) != 0)
        out.insert(out.end(), chunk, chunk + got);
}

// Frames until `bit` rises in REG_INT_FLAGS (reading it clears every flag).
uint32_t WaitFor(example::Host& host, uint32_t bit, std::vector<int16_t>& out)
{
    uint32_t frames = 0;
    bool raised = false;
    while (!raised && frames < kMaxFrames)
    {
        Frame(host, out);
        ++frames;
        raised = (host.Read8(REG_INT_FLAGS) & bit) != 0;
    }
    if (!raised)
        example::Host::Fail("the interrupt never came");
    return frames;
}

void Put16(std::ofstream& f, uint32_t v) { f.put(static_cast<char>(v)).put(static_cast<char>(v >> 8)); }
void Put32(std::ofstream& f, uint32_t v) { Put16(f, v & 0xFFFF); Put16(f, v >> 16); }

// A mono 16-bit PCM WAV file.
void WriteWav(const char* name, const std::vector<int16_t>& samples)
{
    constexpr uint32_t kFmtSize = 16, kPcm = 1, kMono = 1, kBits = 16, kBytes = kBits / 8, kHeaderRest = 36;
    std::ofstream f(name, std::ios::binary);
    const uint32_t data = static_cast<uint32_t>(samples.size() * kBytes);
    f << "RIFF";
    Put32(f, kHeaderRest + data);
    f << "WAVEfmt ";
    Put32(f, kFmtSize);
    Put16(f, kPcm);
    Put16(f, kMono);
    Put32(f, kSampleRate);
    Put32(f, kSampleRate * kBytes);
    Put16(f, kBytes);
    Put16(f, kBits);
    f << "data";
    Put32(f, data);
    for (int16_t s : samples)
        Put16(f, static_cast<uint16_t>(s));
}

int Peak(const std::vector<int16_t>& samples, size_t from, size_t to)
{
    int peak = 0;
    for (size_t i = from; i < to; ++i)
        peak = std::max(peak, std::abs(static_cast<int>(samples[i])));
    return peak;
}

} // namespace

int main()
{
    const std::vector<uint8_t> rom = example::LoadRom(nullptr);
    example::Host host(&rom);
    host.Boot();
    host.Write8(REG_INT_MASK, INT_SOUND | INT_PLAYBACK);
    if (EveSetAudioOutput(host.chip(), kSampleRate * kSeconds) != 0)
        example::Host::Fail("no memory for the sound buffer");
    std::vector<int16_t> heard;
    host.Read8(REG_INT_FLAGS);

    // 1. Sound effects: the piano, one note after another; a new trigger ends the last one.
    // Without the ROM image the effects have no data and stay silent.
    std::printf("ROM image: %s\n", rom.empty() ? "none: the effects are silent" : "loaded");
    host.Write8(REG_VOL_SOUND, kVolume);
    for (uint8_t note : kNotes)
    {
        host.Write16(REG_SOUND, static_cast<uint16_t>(note << 8 | kPiano));
        host.Write8(REG_PLAY, 1);
        for (uint32_t i = 0; i < kNoteFrames; ++i)
            Frame(host, heard);
    }
    host.Read8(REG_INT_FLAGS);
    const uint32_t pianoEnd = WaitFor(host, INT_SOUND, heard);
    std::printf("piano: last note rang %u more frames, REG_PLAY %u\n", pianoEnd, host.Read8(REG_PLAY));
    const size_t effects = heard.size();

    host.Write16(REG_SOUND, kCowbell);
    host.Write8(REG_PLAY, 1);
    std::printf("cowbell: %u frames\n", WaitFor(host, INT_SOUND, heard));

    // 2. Playback: a 440 Hz tone, 8-bit signed, at 11025 Hz; the chip resamples it to 48 kHz.
    std::vector<uint8_t> tone(kToneLength);
    for (uint32_t i = 0; i < kToneLength; ++i)
        tone[i] = static_cast<uint8_t>(static_cast<int8_t>(
            std::lround(kToneAmplitude * std::sin(2.0 * kPi * kToneHz * i / kToneRate))));
    host.Write(kToneAddress, tone.data(), tone.size());
    const size_t playbackFrom = heard.size();
    host.Write8(REG_VOL_PB, kVolume);
    host.Write32(REG_PLAYBACK_START, kToneAddress);
    host.Write32(REG_PLAYBACK_LENGTH, kToneLength);
    host.Write16(REG_PLAYBACK_FREQ, kToneRate);
    host.Write8(REG_PLAYBACK_FORMAT, kFormatLinear);
    host.Write8(REG_PLAYBACK_LOOP, 0);
    host.Write8(REG_PLAYBACK_PLAY, 1);
    const uint32_t toneFrames = WaitFor(host, INT_PLAYBACK, heard);
    const uint32_t readptr = host.Read32(REG_PLAYBACK_READPTR);
    std::printf("tone: %u frames, REG_PLAYBACK_READPTR 0x%X (the end: 0x%X)\n", toneFrames, readptr,
                kToneAddress + kToneLength);

    WriteWav("sound.wav", heard);
    const int effectPeak = Peak(heard, 0, effects);
    const int tonePeak = Peak(heard, playbackFrom, heard.size());
    std::printf("sound.wav: %zu samples (%.2f s); peaks: piano %d, tone %d\n", heard.size(),
                static_cast<double>(heard.size()) / kSampleRate, effectPeak, tonePeak);

    const bool ok = readptr == kToneAddress + kToneLength && tonePeak > 0 && (rom.empty() || effectPeak > 0);
    std::printf("%s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
