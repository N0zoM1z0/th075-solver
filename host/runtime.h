// Interface between the native PE host (runtime.c) and its embedding program.
#pragma once
#include <stdint.h>

// Main-loop iterations so far. Incremented right before the frame hook runs.
extern uint64_t g_frame;
// Virtual boot time in milliseconds. WinMain calls srand(timeGetTime()), so this
// value determines the initial CRT random state. Set it before runtime_run().
extern uint32_t g_time_base;
// DirectInput keyboard state (DIK codes, 0x80 = pressed) returned to the game by
// GetDeviceState. Cleared before every frame hook; the hook sets the keys that
// the coming scene update will read.
extern uint8_t g_keys[256];
// Win32 TLS slots. Slot 0 holds the VC7.1 CRT per-thread data of the main
// thread; its _holdrand (rand() state) lives at offset 0x14.
extern void *g_tls[64];
// WinMain's EBP, captured on every PeekMessageA call.
extern uint32_t g_winmain_ebp;
extern int g_trace;
extern uint32_t g_present_count, g_textures_created;

// Called once per main-loop iteration, before the current scene updates.
void runtime_set_frame_hook(void (*hook)(void));
// Load <game_dir>/th075.exe and run it from its entry point. Does not return
// while the game runs; the hook decides when the process exits.
int runtime_run(const char *game_dir);

// Optional SIGPROF sampler over the PE image; prof_dump writes prof.txt.
void prof_start(void);
void prof_dump(void);

static inline uint32_t *crt_holdrand_ptr(void) {
    return g_tls[0] ? (uint32_t *)((uint8_t *)g_tls[0] + 0x14) : 0;
}
