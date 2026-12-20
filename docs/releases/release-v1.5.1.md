Moving NULD to an MX4SIO card works: a fixed MX4SIO driver, and the move copies only NULD itself.

## Fixed

- **Moving NULD to an MX4SIO card stopped with "Copy differs" on launcher.elf.** The MX4SIO driver NULD carried
  (the one in the ps2dev v2.0 toolchain) lacks two later fixes: after a transfer that stopped part way, it retried from
  the first sector instead of the next one, so a write could put data in the wrong place and a read could return the
  wrong sectors, both reported as fine. NULD now builds the driver itself with those fixes, plus one of its own: a
  sector the card rejects is written again instead of skipped. The memory card launcher uses the same driver.
- **A file that reads back wrong is read again, then written again.** If the second read matches, the first read was
  the bad one and the file stays; if not, the file is written once more. Both attempts go to `launcher.txt`.
- **The move copies only NULD**: `launcher.elf`, `nuld/` and `neutrino/`. Covers (where **Covers on** says), apps
  (`APPS/`), PS1 games (`POPS/`) and each game's saves (`VMC/`, next to the game) stay where they are, and deleting
  the old copy only removes what a move copies. A partial copy from v1.5 is picked up where it stopped: files already
  there and equal are skipped, and the covers, saves and apps v1.5 copied are left as they are and listed.
- **The move writes to `launcher.txt`** (it wrote nowhere on a console): each file with its size and time, and for a
  file that does not match, the sizes, CRCs and the first byte that differs. The summary on screen shows those numbers
  too.
- `launcher.elf` is copied from the drive NULD runs from when the running file is not a whole `launcher.elf`.

## Known issues

- **Apps after a move.** NULD lists the apps of the drive it runs from: after moving it to MX4SIO, apps left on the
  USB do not show. Copy `APPS/` over by hand if you want them there.

## Updating

With the network cable in, START at the update notice. Otherwise copy `launcher.elf` from the zip over the one on your
drive (`neutrino/` did not change).
