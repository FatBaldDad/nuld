---
name: build
description: Build NULD (launcher.elf, boot stub, nuld_hash, the Neutrino fork) and run the host self-tests. Use before any test on PCSX2 or a console, after editing src/, boot/, assets/ or the Makefile, and before opening a PR.
---

# Build and test NULD

Toolchain: ps2dev v2.0 with the wolfSSL and libjpeg ports (`/usr/local/ps2dev`). On Windows everything runs in WSL:

```
MSYS_NO_PATHCONV=1 wsl bash /mnt/<drive>/<path-to-repo>/build.sh            # launcher.elf
MSYS_NO_PATHCONV=1 wsl bash /mnt/<drive>/<path-to-repo>/build.sh test       # host self-tests
```

On Linux: `./build.sh`, `./build.sh test`.

| Target | Output | Notes |
|---|---|---|
| `make` | `launcher.elf` (repo root, stripped) | objects and generated C in `build/`; builds `boot.elf` and `boot/loader/loader.elf` on the way |
| `make test` | `<module> selftest ok` per module | host `cc` with libssl, libjpeg and libpng; no ps2sdk needed |
| `make nuld_hash` | static helper for the game server | |
| `tools/build_neutrino.sh` | `dist/neutrino/` | clones ps2max32/neutrino at the pinned base and applies `third_party/neutrino-igr`; runs in ps2max's container (command at the top of the script) |
| `make THEME=n` | that theme, whatever config.ini says | for testing a theme in PCSX2 |
| `make BENCH=1` | Torres timing per part | |
| `make clean` | | |

Steps:
1. Build. A failure in a generated file (`build/*_irx.c`, `build/sfx_*.c`) after an interrupted build: `make clean`
   and build again.
2. Run `make test`. It also runs `tools/po.py check`: every `_()` text translated in `po/*.po` and `src/data/lang_tab.h` up to date.
3. Report the ELF size (`ls -l launcher.elf`). A size jump you can't explain is worth a look.

Edited `tools/font.py`, `ui_art.py` or `logo.py`? Run the script; it rewrites `src/data/`. Never edit `src/data/`
by hand.
