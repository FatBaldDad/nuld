NULD on any drive, moved there from the console, an update notice that says what's new, and every game option
explained.

## New

- **NULD runs from any drive.** Start `launcher.elf` from an MX4SIO card, the internal HDD (exFAT or an APA
  partition), iLink or an MMCE, not only the USB: NULD keeps its settings, covers and memory cards on the drive it was
  started from. The memory card launcher (`BOOT/NULD.ELF`) finds that drive by itself, so FreeMcBoot / OSDMenu can
  start NULD with no USB plugged in.
- **Move NULD to another drive from the console.** START, SYSTEM tab, **NULD on**: pick MX4SIO, HDD (exFAT) or iLink
  and press X. NULD shows how much room it needs, copies `launcher.elf`, `neutrino/`, `nuld/`, covers, virtual memory
  cards and apps with a progress bar, checks every file, points the memory card launcher at the new drive and
  restarts from it. The copy on the USB is kept until you choose to delete it (your saves in `VMC/` and `POPS/` are
  never deleted). If anything fails, NULD stays where it was.
- **The update notice tells you what's new.** Before installing, the notice shows the new version's notes, its date
  and its size. "Don't remind me" skips that version (SYSTEM tab, **Skipped version**).
- **Every game option explained.** Each row of a game's △ panel has a help line: what it does and when to try it.
  **Video compatibility** now reads Off / Type 1 / Type 2 / Type 3 instead of a bare number, and is dimmed when the
  game's video is native (it only applies to 480p and 1080i). The compatibility modes (fast reads, synchronous reads,
  no syscall hooks, emulate DVD-DL, fix buffer overrun) say which symptoms they fix. The phone / PC settings page
  shows the same.

## Fixed

- Links to the Jellyfin player point at its new name, `danielnuld/nuld-jellyfin`.

## Known issues

- **New drives, new code.** Starting from MX4SIO, HDD, iLink or MMCE and moving NULD between drives have only run in
  an emulator so far. Back up your USB's `VMC/` and `nuld/` folders before moving NULD. If something goes wrong, send
  us `launcher.txt` (the lines that start with `home`).
- **No free-space check before a move.** NULD shows the room it needs; if the drive fills up during the copy, it
  undoes the copy and stays where it was.
- **PS1 games need NULD on the USB**, as before (POPStarter only reads the USB).
- **MX4SIO and MMCE do not go together**, as before.

## Updating

With the network cable in, START at the update notice. Otherwise copy `launcher.elf` **and** `neutrino/` from the
zip over the ones on your drive.
