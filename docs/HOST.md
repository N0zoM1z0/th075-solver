# Native host

`host/runtime.c` runs the retail Japanese TH075 v1.11 executable
(SHA-256 `bd441e99…22c98`) natively inside a 32-bit Linux process. There is
no Wine and no recompilation: the game executes its own machine code, so
gameplay arithmetic is the retail arithmetic.

## How it works

| Piece | What the host does |
| --- | --- |
| Image | Maps the PE at its fixed base `0x400000` (it has no relocations) and copies the sections. |
| Imports | Binds all 158 imports (KERNEL32, USER32, GDI32, WINMM, ADVAPI32, ole32, d3d8, DINPUT8) to stubs. |
| FS / TEB | Installs an LDT entry for a fake TEB/PEB; SEH frames use `fs:[0]` as on Windows. |
| Threads | The frame-pacing event pump and the audio streaming worker are not started; waits return at once. |
| Time | `timeGetTime` and friends return a virtual clock: boot time plus 1000/60 ms per main-loop iteration. WinMain seeds `srand` from it. |
| Direct3D 8 | Null device: every resource is described faithfully, every lock returns one shared scratch buffer. `CreateDevice` sets the x87 control word to 24-bit precision, as Direct3D does without `D3DCREATE_FPU_PRESERVE`. |
| DirectInput 8 | The keyboard's `GetDeviceState` returns `g_keys`, which the embedding program sets every frame. |
| DirectSound 8 | Null device and buffers. |
| Files | Paths resolve case-insensitively inside the game directory. |
| Frame hook | `PeekMessageA` runs once per main-loop iteration; a naked trampoline records WinMain's EBP so the hook can read the scene state and scene pointer. |

The runtime needs about 25 MB of resident memory and boots to the first
battle frame in under a second.

## Facts the environment relies on

All addresses come from the reconstruction (github.com/N0zoM1z0/th075) and
are collected in `host/game.h`.

- Battle polls the keyboard exactly once per frame
  (`BattleScene::PollPauseShortcut`), so per-frame key state is the complete
  input interface.
- The only randomness is the CRT `rand()`; its state for the main thread is
  `_holdrand` at offset 0x14 of the TLS slot 0 block.
- Replays record P1 input, the CPU's per-frame AI output and every recorded
  random sample, so retail playback does not re-run the AI.
- Difficulty is byte 86 of `config.ini` (the Options-menu setting).
- On Hard and Lunatic the CPU guards every guardable hit whenever its current
  frame allows guarding (`Fighter::SelectHitResponse`: `choice = 16`); Easy and
  Normal skip a random share of guards.

## Determinism

`fork()` of a process at a frame boundary is an exact savestate: two children
fed the same inputs produce identical fighter states and CRT random state,
also across separate processes started with the same boot time. The
environment uses this only as an episode reset (see `host/env.c`).

## Retail equivalence

`python -m th075rl.retail <replay>` plays a host-recorded replay on the
unmodified executable under Wine (private prefix, Xvfb, xdotool) and reads the
final state from the game process. On November 28, 2026 three E001 replays
ended with exactly the same health and rounds on retail as in the host
(10000, 8551 and 8477 P1 HP; `experiments/E001-normal-youmu-ppo/retail-check.json`).
Later the same day a complete Lunatic Arcade clear from A006 (ten matches,
one record each) played back on retail with every match won and P1's
remaining health identical to the host in all ten
(`experiments/arcade/A006-E007-plus-suika-lunatic/retail-check.json`).
On November 29, 2026 five complete Lunatic Story 1CCs from S006 (seven
stages each, one replay per run) played back on retail with every stage won
and P1's health and rounds at each stage's end identical to the host
(`experiments/story/S006-E015-E024-E023-E025g-E021-E020/retail-verification.json`).
This is evidence, not proof, of frame-exact equivalence; Windows playback has
not been checked yet.

## Determinism

A native run is a function of the seed, the bundle and the game data only:

- The game's heap (HeapAlloc family) is an arena of its own at 0x20000000
  with a deterministic size-class allocator, and VirtualAlloc without an
  address allocates in order from 0x60000000. On glibc's heap, shared with
  the host, block addresses moved with host allocations and binary size,
  and the game reads some fields of fresh blocks before writing them: the
  same Story run cleared with one build and lost at stage 4 with another
  that differed only by code that never ran.
- The frame hook runs on a stack of its own.

The retail game has its own heap, so a native run and a retail run from the
same seed are not expected to agree; replays are: they carry the inputs,
the CPU's decisions and the recorded random samples.

The game's Arcade playback does not stop after the last record: it loads one
more battle with no input, in which both fighters stand still. Both the host
(`--playback`) and the retail check stop after the expected number of matches.
