# Handoff

**2026-12-28.** First commit of this repository. The game was developed privately from 2026-12-18; `docs/COMPLETED.md` tells what was done and found.
Its sound and its physics became libraries of their own, now submodules here.

- **Public since 2026-12-29**: this repository and its three libraries, with the site at https://intake.chalkwalkmusic.com (the game in the browser at `/play/`) and the sound lab at https://enginesound.chalkwalkmusic.com. A push to `main` is public at once and deploys the site again (`.github/workflows/deploy.yml`, variable `PUBLISH_SITE`). Released, both as pre-releases: 0.1.0 (2026-12-29) and 0.2.0 (2026-12-30, of 8f614a0), their files taken from the Build workflow's artifacts (`tools/draft-release`).
- Windows and macOS have never been played by a person. The Windows program has been started under Wine, from a folder with an accent too; the game has started in Firefox.
- Checked before going public (2026-12-29, `docs/COMPLETED.md`): the histories, a fresh clone, all four builds, and the game under AddressSanitizer and UBSan everywhere it can be driven.
- **2026-12-31**: a review's plan carried out (docs/COMPLETED.md, the sections of that date): controls and settings, less work for the processor, presets that differ, a card at a race's end, faults in the picture, names for the cars, engines to hear on the site. `libs/vehicle` has a commit of its own that this repository points to: push it first.
- Next: `ROADMAP.md`, "A game people want to play".
