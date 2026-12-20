# NULD — a game launcher for the PlayStation 2

**English** · [Español](README.es.md) · [Português](README.pt-BR.md)

NULD is a launcher that runs on a real PS2. It lists your games with their covers, starts them through
[Neutrino](https://github.com/rickgaiser/neutrino), and adds what a modern console menu has: covers downloaded by the
console itself, 3D save icons, virtual memory cards per game, an in-game menu, games served from a home server, and
RetroAchievements on real hardware. In English, Spanish and Portuguese.

**Website, screenshots and videos:** https://danielnuld.github.io/nuld/
**Videos:** [trailer](https://youtu.be/w4V8aKWTCJw) · [setup guide](https://youtu.be/eqTNBGMIEXo)
**Download:** [latest release](https://github.com/danielnuld/nuld/releases/latest)

Called ORBIT until v1.1. Upgrading keeps everything: the first boot moves `orbit/` to `nuld/`, keeps
`BOOT/ORBIT.ELF` up to date next to the new `BOOT/NULD.ELF`, and keeps using `VMC/ORBIT.bin` as the shared card.

![Home screen](site/img/home-carousel.jpg)

## Features

- **Three views** of your library (carousel, grid, list) at 60 frames per second, with filters (All, Favourites, PS2, PS1,
  Apps) and an animated splash. Measured on the console: a median frame takes under 5 ms of the 16.7 ms budget.
- **Covers downloaded by the PS2**, over HTTPS from [xlenore/ps2-covers](https://github.com/xlenore/ps2-covers),
  decoded and dithered on the console, saved to the USB. No PC step.
- **3D save icons**: the newest save of each game, read from the memory card, spinning on the detail card.
- **Every source Neutrino knows**: USB, internal HDD (exFAT or HD Loader), MX4SIO, iLink, MMCE, UDPBD, and a
  **home game server** (udpfs + NULD's catalog service) whose games list instantly and keep every feature.
- **Virtual memory cards**, one per game (or one shared), created on first play, on the game's own device.
- **Per-game options** (△): video mode forced to 480p or 1080i, compatibility modes, memory card, each explained on screen. No 720p: the GS
  only scales lines by whole numbers, so a game's ~448 lines would come out squashed or cropped; 1080i fills an HDTV best.
- **Favourites**: mark a game from its △ panel (PS1 games and apps too) and the FAV filter lists them.
- **Settings from your phone or PC**: the setup panel's PHONE tab (START, with the network up) shows an address
  and a QR code. Open it on a phone or PC on the same network to change every setting, mark favourites and set
  each game's options; changes show on the TV and are saved at once. See the wiki's
  [Web config](https://github.com/danielnuld/nuld/wiki/Web-Config).
- **CRT TVs**: the menu is 720p, which a CRT shows as a black screen. Press **L2+R2** together (it works blind) to
  switch it to 480i (576i on PAL consoles) and back; it is saved as `[video] pantalla` in `config.ini`. In 480i the
  games default to their native mode too.
- **In-game menu**: hold L1+L2+R1+R2+START+SELECT in any game to pause it and restart or power off; plus direct
  restart and power-off combos (In Game Reset).
- **RetroAchievements on the console**: the launcher identifies each game (rcheevos-compatible hash), shows how many
  achievements it has (○ opens the full list with your progress), and while you play an agent inside the game streams
  its memory to the [xeRAbora](https://github.com/hacan359/xerabora) client on your home network, which unlocks the
  achievements on your profile.
- **Discs, PS1 and apps**: boots the disc in the drive, PS1 games through POPStarter, and homebrew from `APPS/`.
- **English, Spanish or Portuguese (Brazil)** (`config.ini [ui] idioma`), including the in-game menu and the config file's comments.
- Companion app: [NULD Jellyfin](https://github.com/danielnuld/nuld-jellyfin), your Jellyfin library on the PS2.

## Quick start

1. **Copy** the release zip's contents to the root of a FAT32 or exFAT USB drive: `launcher.elf` and `neutrino/`.
   Put your PS2 ISOs in `DVD/` (and CD games in `CD/`). ZSO files work too, and take less space
   (`maxcso --format=zso --block=2048`: 2048-byte blocks, as for OPL).
2. **Start** `mass0:/launcher.elf` from uLaunchELF or FreeMcBoot (for example as FMCB's autoboot).
3. **Set up**: the first boot opens the setup wizard (START reopens it): language, game sources, memory card,
   video, network, the memory card for `BOOT/NULD.ELF` and how FreeMcBoot 1.966 starts it (autoboot, a button or
   its menu; the original `FREEMCB.CNF` is kept as `.bak`). Every setting is also in `nuld/config.ini`, commented.
4. **Play**: pick a game, press ✕.

Optional:
- **Covers**: plug in the network cable; missing covers download at boot. If you see "No DNS", set
  `[red] dns = 1.1.1.1` in config.ini. Your own covers: `python3 tools/covers.py IN_DIR OUT_DIR` (numpy, Pillow)
  turns PNG/JPG files named by serial (`SLUS-21376.png`) into the `.c16` pair that goes in `mass0:/covers/`.
- **Back to NULD from a game**: with FMCB set to autoboot `BOOT/NULD.ELF` (the wizard does it), "Restart" in
  the in-game menu brings you back.
- **MemCard PRO 2 / SD2PSX**: they switch to the game's own card when a game starts. To save there instead of the
  USB's virtual card, set the game's memory card to `fisica` (△, or `[memorycard] modo = fisica` for every game).
- **Achievements**: run the xeRAbora client (signed in to your RetroAchievements account) on a PC or server on the
  same network. Use [v0.1.0-alpha.9](https://github.com/hacan359/xerabora/releases/tag/v0.1.0-alpha.9), the version
  NULD is tested with: xeRAbora is in active development and newer releases may change the protocol.
- **Home game server**: on a Linux box, run Neutrino's `udpfs_server.py` and NULD's `server/nuld_catalog.py`
  (zip, `server/`) over `<root>/DVD`; set `[juegos] origen = usb, udpfs` and `servidor = <server IP>`. Use a cable.
  ZSO files (`maxcso --format=zso --block=2048`) are served too, decompressed on the server
  (`--enable-compression`, Python's `lz4`).
  Any other udpfs server (Server2PS2, ...): leave `servidor` empty and set a fixed `[red] ip`; no online covers or
  achievements then.
- **From an MMCE instead of a USB** (SD2PSX, MemCard PRO 2): copy the same files to the card's SD and start
  `mmce0:/launcher.elf` (point FMCB's autoboot straight at it). Settings, covers and Neutrino live on the card; PS1
  games need NULD on a USB; MX4SIO can't be used alongside.
- **Status**: SELECT shows each game source (games found, or why it failed) and the network.

The full guide is on the [website](https://danielnuld.github.io/nuld/#guide) and in the setup video.

## Requirements

- A PS2 that can run homebrew (FreeMcBoot or similar). Tested on a slim SCPH-75001.
- A USB drive (FAT32; exFAT for ISOs over 4 GB).
- Network (optional): built-in Ethernet on slim models, the network adapter on fat ones. Wired.

## Building

Toolchain: [ps2dev](https://github.com/ps2dev/ps2dev) v2.0 (with the wolfSSL and libjpeg ports) on Linux or WSL.

```
./build.sh                       # launcher.elf
./build.sh test                  # host selftests
tools/build_neutrino.sh          # the Neutrino fork: neutrino.elf, ee_core.elf, raagent.irx (dist/neutrino)
./build.sh nuld_hash             # the game server's helper (static)
```

Layout: `src/` the launcher (`launcher.c` is `main`; one file per part: config, saves, covers, games, views,
home, launch...), `src/data/` fonts, UI art and logo baked by `tools/font.py`, `ui_art.py` and `logo.py`,
`boot/` the memory-card stub and the loader that starts Neutrino, `assets/` the sounds and fonts they come from,
`tools/` release and server scripts, `site/` the website, `docs/` guides and release notes (`docs/releases/`).

More in the [wiki](https://github.com/danielnuld/nuld/wiki) (configuration, sources, server, architecture,
releases). To contribute, see [CONTRIBUTING.md](CONTRIBUTING.md); everyone taking part follows the
[Code of Conduct](CODE_OF_CONDUCT.md).

## Credits

- [Neutrino](https://github.com/rickgaiser/neutrino) by Maximus32 (AFL-3.0), which loads the games; NULD ships a
  fork with the in-game menu and the achievements agent (`third_party/neutrino-igr`, AFL-3.0).
- [Open PS2 Loader](https://github.com/ps2homebrew/Open-PS2-Loader) (AFL-3.0): the In Game Reset technique.
- [xeRAbora](https://github.com/hacan359/xerabora) (MIT client): the RetroAchievements protocol and PC client;
  [rcheevos](https://github.com/RetroAchievements/rcheevos) (MIT): the hash algorithm.
- [ps2sdk](https://github.com/ps2dev/ps2sdk), wolfSSL, libjpeg; covers from
  [xlenore/ps2-covers](https://github.com/xlenore/ps2-covers); fonts Unbounded, Sora, Space Mono (SIL OFL).
- Developed with [Claude Code](https://claude.com/claude-code) (Anthropic) as the coding assistant, with the
  OpenSpec, Ponytail and CodeGraph plugins.

## License

GPL-3.0 (the launcher statically links wolfSSL, GPL-3.0+). The Neutrino fork in `third_party/neutrino-igr` is
AFL-3.0, as Neutrino.
