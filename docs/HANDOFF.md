# Rata: handoff notes for agents

Read first: `/Users/hene/Documents/86box/CLAUDE.md` (workshop rules: VM lock, VC6 dialect, build), `STATUS.md`,
`docs/DESIGN.md`, then your task in `docs/TASKS.md`. Research is in `docs/research/` (DATA, RULES, ROLLING_STOCK,
GENRE). The project is `~/Documents/86box/Shared/dev/rata/` = `M:\dev\rata` in Win98.

## Layout
| Path | What | Notes |
|---|---|---|
| `core/` | portable sim core (C-style C++) | rules: DESIGN §2.1. `rt_types.h` and `rt_path.h` are contracts owned by the main session: don't change them without asking (report what you need) |
| `core/tests/` | Mac unit tests and synthetic test paths | |
| `simcli/` | headless driver: runs a path + consist + input script/autopilot, writes CSV/text logs | builds with Mac clang and VC6 |
| `tools/` | Mac Python tools (stdlib + Pillow; run with `python3 -I`) | `tools/cache/` = pinned raw Infra/rail API JSON |
| `data/stock/` | vehicle and consist text files | |
| `data/services/` | baked services: path (`.rrp`) + service text (`.svc`) | |
| `win98/`, `engine/` | Win98 front end (M2) | |
| `snd/`, `data/snd/` | sound generators (stdlib Python) + Mac mix previews; the generated WAVs | `docs/SOUND.md` (T7) |

## Conventions
- **Core rules:** no platform headers in `core/` (only `<string.h>`, `<math.h>` for `sqrtf`/`fabsf`-level calls).
  No STL, exceptions, RTTI, `long long`, `<stdint.h>`, `double` in the sim step, or `malloc` (use `RtArena`).
  Declare variables at the top of blocks; don't reuse `for (int i...)` names in the same scope (VC6).
- VC6 reserved words: never use `near`, `far`, `huge`, `pascal`, `cdecl`, `interface` as identifiers (VC6 errors).
- File names: core files are `rt_*.h/.cpp`. Keep each file under ~1500 lines.
- **Determinism:** fixed `dt = 1/60 s`. No reading the time or random numbers without a seed passed in.
- **Float rules (mandatory in core, for bit-exact Mac = VC6-in-86Box replays):** read the header of
  `core/rt_math.h`. In short: one float operation per statement (assign every result before reusing it, no
  arithmetic inside comparisons/returns/call arguments), `f` suffix on literals, no `double`, no ints > 2^24 to
  float, Mac `-ffp-contract=off`, VC6 `/Op`. Check with `simcli -hash` on both (docs/PHYSICS.md §6).
- The core API and hooks for new modules: `docs/PHYSICS.md` (`rt_sim.h`, `rt_sim_int.h`, `sim_set_demand`,
  event code ranges 100+ signals, 200+ JKV, 300+ service/vigilance).
- **Units in code:** SI internally (m/s, N, kg, Pa or bar where named `_bar`); positions `s32` mm. Names
  carry units when not SI: `speed_kmh`, `p_bar`, `len_mm`.
- Text files read by Win98 tools (`.bat`, `.ini`, `.rc`, `Makefile`) use CRLF. Data text files read by the core
  accept LF or CRLF.
- Build at `/W3` with no warnings in VC6; `-Wall -Wextra` clean on the Mac (`clang++ -std=c++98 -pedantic`
  where possible).
- Logs and stat dumps over screenshots for logic; the user debugs from text logs too.

## VM A (shared with 86box-4d and 86box-d5)
- Wave-1 agents only need short builds: `~/Documents/86box/samba/vmlock status` first; if **anyone** holds the
  lock, don't touch VM A at all (wait or skip and report). If free: `~/Documents/86box/samba/w98 build rata <target>`.
- Never launch GUI programs, never touch `M:\dev\dw_vma` or other projects.

## Data licences
Fintraffic / Digitraffic data: CC BY 4.0, attribution `Source: Fintraffic / digitraffic.fi, license CC 4.0 BY`.
OSM (ODbL) is only a lookup for signal aspect sets: don't ship OSM-derived geometry or tags in data files.
