// SPDX-License-Identifier: GPL-3.0-or-later
// Checks the sound host (src/audio/fmod_host.cpp) when the game releases a sound that is still
// in use, and with sound files whose sizes are wrong: a sound the game fills is not freed while
// the mixer is in its callback, one still loading is freed only once, one still queued is never
// opened, and a WAV or sample bank that claims more than it holds is not read past its end. All
// the sounds are made up here; it needs the decomp for FMOD's header and the Vorbis decoder, so
// it is not run by CI. From the repository's root, with D3 the decomp's folder and OUT an empty
// one:
//
//   V=$D3/src/Contrib/Contrib/OggVorbis
//   for f in $V/libogg/src/*.c $V/libvorbis/lib/*.c src/audio/ogg_alloc.c src/audio/libatrac9/*.c; do
//       cc -w -O1 -funsigned-char -I $V/libogg/include -I $V/libvorbis/include -I $V/libvorbis/lib \
//           -c "$f" -o "$OUT/$(basename "$f").o"; done
//   c++ -w -std=c++17 -g -fsanitize=address -I src -I $D3/src -I $V/libogg/include \
//       -I $V/libvorbis/include tools/test_sound_release.cpp src/audio/fmod_host.cpp \
//       src/audio/sound_effects.cpp src/audio/atrac9_bank.cpp src/host/pack.cpp src/host/zar.cpp $OUT/*.o -o $OUT/test && $OUT/test
#include "Contrib/Contrib/fmodstudiosrc11005/lowlevel_api/src/fmod.h"
#include "host/pack.h"

#include <atomic>
#include <chrono>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern "C" {
struct D3VorbisSetup { unsigned id, size; const unsigned char * data; };
extern const D3VorbisSetup d3_vorbis_setups[1] = {};
extern const unsigned d3_vorbis_setup_count = 0;
static void (*g_mix)(float *, int);
int d3_audio_start(int, void (*mix)(float *, int))
{
    g_mix = mix;
    return 1;
}
void d3_at_quit(void (*)(void)) {}
}

namespace {

int g_failures;
void Check(bool ok, const char * what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
    g_failures += ok ? 0 : 1;
}
void Sleep(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

std::atomic<bool> g_inCallback, g_callbackDone;
FMOD_RESULT SlowRead(FMOD_SOUND *, void *, unsigned)
{
    g_inCallback = true;
    Sleep(100);
    g_callbackDone = true;
    return FMOD_OK;
}

std::vector<unsigned char> g_file;
std::atomic<int> g_opened;
std::atomic<bool> g_hold;
FMOD_RESULT Open(const char *, unsigned * size, void ** handle, void *)
{
    g_opened++;
    while (g_hold)
    {
        Sleep(1);
    }
    *size = static_cast<unsigned>(g_file.size());
    *handle = new unsigned(0);
    return FMOD_OK;
}
FMOD_RESULT Close(void * handle, void *)
{
    delete static_cast<unsigned *>(handle);
    return FMOD_OK;
}
FMOD_RESULT Read(void * handle, void * to, unsigned want, unsigned * got, void *)
{
    unsigned & at = *static_cast<unsigned *>(handle);
    unsigned left = static_cast<unsigned>(g_file.size()) - at;
    *got = want < left ? want : left;
    memcpy(to, g_file.data() + at, *got);
    at += *got;
    return FMOD_OK;
}
FMOD_RESULT Seek(void * handle, unsigned to, void *)
{
    *static_cast<unsigned *>(handle) = to;
    return FMOD_OK;
}

void Put(std::vector<unsigned char> & v, size_t at, unsigned n)
{
    for (int i = 0; i < 4; i++)
    {
        v[at + i] = static_cast<unsigned char>(n >> (8 * i));
    }
}

// 100 frames of 16-bit mono, saying its samples take <claim> bytes.
std::vector<unsigned char> Wav(unsigned claim)
{
    std::vector<unsigned char> v(44 + 200);
    memcpy(&v[0], "RIFF", 4);
    memcpy(&v[8], "WAVEfmt ", 8);
    Put(v, 16, 16);
    Put(v, 20, 1 | 1 << 16);
    Put(v, 24, 48000);
    Put(v, 28, 96000);
    Put(v, 32, 2 | 16 << 16);
    memcpy(&v[36], "data", 4);
    Put(v, 40, claim);
    return v;
}

unsigned Frames(FMOD_SYSTEM * system)
{
    FMOD_SOUND * sound = nullptr;
    unsigned frames = 0;
    FMOD_System_CreateSound(system, "made-up", FMOD_2D, nullptr, &sound);
    FMOD_Sound_GetLength(sound, &frames, FMOD_TIMEUNIT_PCM);
    FMOD_Sound_Release(sound);
    return frames;
}

void TestCallback(FMOD_SYSTEM * system)
{
    FMOD_CREATESOUNDEXINFO info = {};
    info.cbsize = sizeof(info);
    info.numchannels = 2;
    info.defaultfrequency = 48000;
    info.length = 48000 * 4;
    info.pcmreadcallback = SlowRead;
    FMOD_SOUND * filled = nullptr;
    FMOD_System_CreateStream(system, nullptr, FMOD_LOOP_NORMAL | FMOD_2D | FMOD_OPENUSER, &info, &filled);
    FMOD_System_PlaySound(system, filled, nullptr, 0, nullptr);
    std::thread mixer([] { float out[512 * 2]; g_mix(out, 512); });
    while (!g_inCallback)
    {
        Sleep(1);
    }
    FMOD_Sound_Release(filled);
    Check(g_callbackDone, "releasing a sound the game fills waits for its callback");
    mixer.join();
}

void TestLoading(FMOD_SYSTEM * system)
{
    g_file = Wav(200);
    g_hold = true;
    g_opened = 0;
    FMOD_SOUND * loading = nullptr, * queued = nullptr, * last = nullptr;
    FMOD_System_CreateSound(system, "one", FMOD_2D | FMOD_NONBLOCKING, nullptr, &loading);
    while (!g_opened)
    {
        Sleep(1);
    }
    FMOD_System_CreateSound(system, "two", FMOD_2D | FMOD_NONBLOCKING, nullptr, &queued);
    FMOD_Sound_Release(queued);
    FMOD_Sound_Release(loading);
    FMOD_System_CreateSound(system, "three", FMOD_2D | FMOD_NONBLOCKING, nullptr, &last);
    g_hold = false;
    FMOD_OPENSTATE state = FMOD_OPENSTATE_LOADING;
    for (int i = 0; i < 2000 && state != FMOD_OPENSTATE_READY; i++)
    {
        Sleep(1);
        FMOD_Sound_GetOpenState(last, &state, nullptr, nullptr, nullptr);
    }
    unsigned frames = 0;
    FMOD_Sound_GetLength(last, &frames, FMOD_TIMEUNIT_PCM);
    Check(state == FMOD_OPENSTATE_READY && frames == 100, "a sound opened after two are released loads");
    Check(g_opened == 2, "a sound released while it waits is not opened");
    FMOD_Sound_Release(last);
}

// A bank of many samples, released while the loader is making a sound of each. Built with
// -fsanitize=thread in place of address, any look at the half-made list is reported.
void TestChildren(FMOD_SYSTEM * system)
{
    const unsigned count = 4000, data = 0x3c + count * 8;
    g_file.assign(data + count * 32, 0);
    memcpy(&g_file[0], "FSB5", 4);
    Put(g_file, 4, 1);
    Put(g_file, 8, count);
    Put(g_file, 12, count * 8);
    Put(g_file, 20, count * 32);
    Put(g_file, 24, 2);                                     // 16-bit samples
    for (unsigned i = 0; i < count; i++)
    {
        Put(g_file, 0x3c + i * 8, 9 << 1 | i << 7);         // 48000 Hz, one channel, where
        Put(g_file, 0x3c + i * 8 + 4, 16 << 2);             // 16 frames
    }
    bool whole = true;
    for (int i = 0; i < 20; i++)
    {
        g_hold = true;
        g_opened = 0;
        FMOD_SOUND * bank = nullptr, * last = nullptr, * child = nullptr;
        FMOD_System_CreateSound(system, "bank", FMOD_2D | FMOD_NONBLOCKING, nullptr, &bank);
        FMOD_System_PlaySound(system, bank, nullptr, 0, nullptr);
        while (!g_opened)
        {
            Sleep(1);
        }
        g_hold = false;
        std::this_thread::sleep_for(std::chrono::microseconds(50 * i));
        FMOD_Sound_Release(bank);
        FMOD_System_CreateSound(system, "bank", FMOD_2D | FMOD_NONBLOCKING, nullptr, &last);
        FMOD_OPENSTATE state = FMOD_OPENSTATE_LOADING;
        while (state != FMOD_OPENSTATE_READY)
        {
            Sleep(1);
            FMOD_Sound_GetOpenState(last, &state, nullptr, nullptr, nullptr);
        }
        unsigned frames = 0;
        FMOD_Sound_GetSubSound(last, count - 1, &child);
        FMOD_Sound_GetLength(child, &frames, FMOD_TIMEUNIT_PCM);
        whole = whole && frames == 16;
        FMOD_Sound_Release(last);
        float out[512 * 2];
        g_mix(out, 512);            // nothing of the released bank is left on a channel
    }
    Check(whole, "a bank released while its samples are being made");
}

void TestSizes(FMOD_SYSTEM * system)
{
    g_file = Wav(200);
    Check(Frames(system) == 100, "a WAV");
    g_file = Wav(0xffffffffu);
    Check(Frames(system) == 100, "a WAV that gives no size for its samples");
}

// A bank whose header sizes add up to a small number only because they wrap round.
void TestBank(FMOD_SYSTEM * system)
{
    g_file.assign(0x80, 0);
    memcpy(&g_file[0], "FSB5", 4);
    Put(g_file, 4, 1);
    Put(g_file, 8, 60000);
    Put(g_file, 12, 0x7fffff00u);
    Put(g_file, 16, 0x80000100u);
    Put(g_file, 24, 2);
    Check(Frames(system) == 0, "a sample bank with impossible sizes");
}

}  // namespace

int main(int argc, char ** argv)
{
    const char * only = argc > 1 ? argv[1] : "";     // callback, loading, children, sizes or bank: that one alone
    FMOD_SYSTEM * system;
    FMOD_System_Create(&system);
    FMOD_System_Init(system, 128, 0, nullptr);
    FMOD_System_SetFileSystem(system, Open, Close, Read, Seek, nullptr, nullptr, 0);
    struct { const char * name; void (*run)(FMOD_SYSTEM *); } const tests[] = {
        {"callback", TestCallback}, {"loading", TestLoading}, {"children", TestChildren},
        {"sizes", TestSizes}, {"bank", TestBank}};
    for (const auto & test : tests)
    {
        if (!*only || strcmp(only, test.name) == 0)
        {
            test.run(system);
        }
    }
    printf("%d failed\n", g_failures);
    fflush(stdout);
    _exit(g_failures != 0);     // as the game closes: the sound threads are still running
}
