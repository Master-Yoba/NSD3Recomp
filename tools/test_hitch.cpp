// Checks the frame-pacing log's "why" sums and hitch snapshots (src/host/hitch.cpp): nothing is
// counted while they are off, nested timers count only their own time, other threads are left
// out, the description, and (Linux, macOS) that a slow main-thread frame is logged with the
// function it was stuck in. No game files are needed:
//
//   c++ -std=c++17 -g -O1 -rdynamic -I src tools/test_hitch.cpp src/host/hitch.cpp src/host/frame_log.cpp
//       src/host/game_clock.cpp src/host/game_pause.cpp -pthread -ldl -o build/test_hitch && build/test_hitch
#include "host/frame_log.h"
#include "host/hitch.h"
#include "host/startup.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <chrono>
#include <string>
#include <thread>

// What hitch.cpp and frame_log.cpp ask the rest of the port.
static std::thread::id g_main = std::this_thread::get_id();
extern "C" int d3_startup_main_thread(void) { return std::this_thread::get_id() == g_main; }
extern "C" double d3_startup_seconds(void)
{
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}
extern "C" void d3_startup_totals(long long count[D3_STARTUP_COUNTERS], long long micros[D3_STARTUP_COUNTERS],
                                  long long bytes[D3_STARTUP_COUNTERS])
{
    memset(count, 0, sizeof(long long) * D3_STARTUP_COUNTERS);
    memset(micros, 0, sizeof(long long) * D3_STARTUP_COUNTERS);
    memset(bytes, 0, sizeof(long long) * D3_STARTUP_COUNTERS);
}
extern "C" int d3_vsync(void) { return 1; }
extern "C" int d3_present_cap(void) { return 0; }
extern "C" int d3_window_refresh(void) { return 60; }
extern "C" int d3_mod_on(const char *) { return 0; }
extern "C" int d3_mod_int(const char *, int fallback) { return fallback; }

static int g_failed;
static void Check(bool ok, const char * what)
{
    printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

static void Spin(double seconds)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    while (std::chrono::steady_clock::now() < end)
    {
    }
}

// The function a snapshot should find: exported (-rdynamic) so dladdr names it.
extern "C" __attribute__((noinline)) void d3_test_stuck_here(double seconds)
{
    Spin(seconds);
    asm volatile("" ::: "memory");
}

int main()
{
    long long sums[2][D3_WHY_KINDS];

    // Off: nothing counted.
    d3_hitch_set(0, 0);
    {
        D3WhyScope scope(D3_WHY_LOCK);
        Spin(0.005);
    }
    d3_hitch_take(sums);
    Check(sums[0][D3_WHY_LOCK] == 0, "off: a timer counts nothing");

    // On: nested timers.
    d3_hitch_set(1, 0);
    d3_hitch_take(sums);    // (this thread is the main thread and, here, also the one showing frames)
    {
        D3WhyScope area(D3_WHY_AREA);
        Spin(0.010);
        {
            D3WhyScope file(D3_WHY_FILE);
            Spin(0.020);
        }
        d3_why_add(D3_WHY_SHADER, 0.004);   // timed by its caller, inside the area wait
    }
    d3_hitch_take(sums);
    const double area = sums[0][D3_WHY_AREA] / 1000.0, file = sums[0][D3_WHY_FILE] / 1000.0;
    printf("  area %.1f ms, file %.1f ms, shader %.1f ms\n", area, file, sums[0][D3_WHY_SHADER] / 1000.0);
    Check(file >= 19 && file < 30, "an inner timer counts its time");
    Check(area >= 5 && area < 16, "an outer timer counts only its own time");
    Check(sums[0][D3_WHY_SHADER] == 4000, "work timed by its caller is counted");

    // Push and pop, and a part of a timer.
    d3_why_push();
    Spin(0.006);
    d3_why_pop(D3_WHY_AREA);
    const double began = d3_why_begin();
    Spin(0.008);
    d3_why_end_part(D3_WHY_CATCHUP, began, 3, 4);
    d3_hitch_take(sums);
    Check(sums[0][D3_WHY_AREA] >= 5500, "push and pop pair up");
    Check(sums[0][D3_WHY_CATCHUP] >= 5500 && sums[0][D3_WHY_CATCHUP] < 7500, "a part of a timer: 3 of 4 ticks");

    // Another thread is not counted.
    std::thread([] {
        D3WhyScope scope(D3_WHY_LOCK);
        Spin(0.005);
    }).join();
    d3_hitch_take(sums);
    Check(sums[0][D3_WHY_LOCK] == 0 && sums[1][D3_WHY_LOCK] == 0, "other threads are left out");

    // The description.
    long long made[2][D3_WHY_KINDS] = {};
    made[0][D3_WHY_LOCK] = 240000;
    made[0][D3_WHY_FILE] = 120000;
    made[0][D3_WHY_GPU] = 400;      // under 1 ms: left out
    made[1][D3_WHY_SHADER] = 30000;
    char text[480];
    Check(d3_hitch_describe(made, text, sizeof text) == 1, "a description when something was counted");
    printf("  %s\n", text);
    Check(strcmp(text, "main thread 240 ms waiting on locks, 120 ms reading files; drawing thread 30 ms making shaders "
                       "and pipelines") == 0, "the description, longest first, under 1 ms left out");
    memset(made, 0, sizeof made);
    Check(d3_hitch_describe(made, text, sizeof text) == 0 && !text[0], "no description when nothing was counted");

#if !defined(_WIN32)
    // A hitch snapshot: a 400 ms main-thread frame spent in d3_test_stuck_here.
    char log[] = "/tmp/d3_test_hitch_XXXXXX";
    const int fd = mkstemp(log);
    fflush(stderr);
    if (fd >= 0 && freopen(log, "w", stderr))
    {
        setenv("D3_HITCH_MS", "250", 1);
        d3_hitch_set(1, 1);
        d3_hitch_main_frame();                  // starts the sampler
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        d3_hitch_main_frame();
        d3_test_stuck_here(0.400);
        d3_hitch_main_frame();                  // ends the slow frame
        Spin(0.030);
        d3_hitch_main_frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        d3_frame_log_flush();
        fflush(stderr);
        FILE * f = fopen(log, "r");
        std::string text;
        char line[1024];
        while (f && fgets(line, sizeof line, f))
        {
            text += line;
        }
        if (f)
        {
            fclose(f);
        }
        remove(log);
        printf("%s", text.c_str());
        Check(text.find("hitch: main thread frame of 4") != std::string::npos, "the slow frame is logged");
        Check(text.find("stack samples") != std::string::npos && text.find(" 0 stack samples") == std::string::npos,
              "its stack was sampled");
        Check(text.find("d3_test_stuck_here") != std::string::npos, "the function it was stuck in is named");
        Check(text.find("/tmp") == std::string::npos && text.find("/home") == std::string::npos, "no folders in the log");
        size_t lines = 0;
        for (size_t at = text.find("hitch: main thread frame"); at != std::string::npos; at = text.find("hitch: main thread frame", at + 1))
        {
            lines++;
        }
        Check(lines == 1, "only the slow frame is logged");
    }
#endif
    printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
    return g_failed ? 1 : 0;
}
