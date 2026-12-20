---
name: release
description: Cut a NULD release - bump the version, write the release notes, update the changelog page, tag, check the draft release CI builds, and leave publishing to the user. Use when the user asks for a new version.
---

# Release

A published release reaches every console through the self-update. Publishing is always the user's step.

1. Make sure master passes CI and the user has tested its build on a console (`console-test` skill).
2. On a branch:
   1. Set `#define NULD_VERSION "vX.Y.Z"` in `src/launcher.h`.
   2. Write `docs/releases/release-vX.Y.Z.md` in the style of the previous notes: a one-line summary, then
      `## New`, `## Fixed` and `## Known issues`, written for users, not developers. After the summary, add the
      update notice's text, which consoles show before installing (up to 4 lines per language, 127 bytes each;
      `tools/make_update.py` signs it into `update.txt`, and without it the summary line is shown in English only):
      ```
      <!-- notice
      en: Power off and restart from the setup panel.
      es: Apagar y reiniciar desde el panel de configuración.
      pt: Desligar e reiniciar pelo painel de configuração.
      -->
      ```
   3. Run `python3 tools/changelog.py` to regenerate `site/changelog.html`. It dates each entry from its tag, so
      run it again after tagging if needed.
3. Open a PR and merge it (squash).
4. Tag the merge commit and push the tag: `git tag vX.Y.Z <commit> && git push origin vX.Y.Z`. The tag must equal
   `NULD_VERSION`, or `tools/make_update.py` stops.
5. `release.yml` then:
   1. builds `launcher.elf`, the Neutrino fork and `nuld_hash`;
   2. packages `NULD-vX.Y.Z.zip`;
   3. signs `update.txt` with the `NULD_UPDATE_KEY` secret;
   4. creates a **draft** release with the notes, the zip and the update files.
6. Check the draft:
   - the assets are the zip, `update.txt`, `update.sig`, `launcher.elf`, `neutrino.elf`, `ee_core.elf`,
     `raagent.irx` and `udpfs_fhi.irx`;
   - the sizes and hashes in `update.txt` match the assets;
   - the notes render correctly.
7. Hand over to the user to publish. Never publish it yourself (`gh release edit --draft=false`).

Building by hand instead of in CI:
`tools/make_release.py vX.Y.Z <official Neutrino dev dir> <udpfs_server.py>`. It signs on the game server over ssh.
