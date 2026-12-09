# NEBULA HUB — audit status

Audit target: fork `demonriel56/nebulahub`, compared with upstream `YamatoXSF/nebulahub`.
Audit date: 2026-12-09.

## Result

This branch is an audit/repair workspace. It is **not an installable release**. No PS4 PKG has been produced or tested on hardware.

## Confirmed blockers

1. **Build workflow is incomplete/broken.** `.github/workflows/build.yml` contains a malformed Docker command (two shell command fragments are concatenated), builds an ELF/FSELF only, and explicitly omits binary `param.sfo` and final PKG assembly. It does not upload the README-promised `nebulahub-pkg` artifact.
2. **Networking is deliberately stubbed.** `src/net/fetcher.cpp`: `initNet()` and `freeNet()` are empty; `httpGet()` and `httpDownload()` always return failure. Manifest refresh and downloads cannot work.
3. **Text rendering is deliberately stubbed.** `src/ui/renderer.cpp`: `Renderer::text()` draws nothing. The UI is therefore not usable as described even if it launches.
4. **Home selection is not wired.** `HomeScreen::update()` handles CROSS with an empty placeholder; no tile navigation occurs.
5. **Installer is incomplete.** `src/install/installer.cpp` does not actually invoke the PS4/GoldHEN package installation mechanism; copying a file to `/data/pkg/` is not proof that it is installed.
6. **Manifest generator overstates catalog counts.** `scripts/gen_manifest.py` reports the number of manifest entries, not the number of individual avatars inside bulk packs. It generates four avatar pack entries and theme pairs only when the Archive.org directory listing matches its simple filename pattern.
7. **Database JSON handling is fragile.** `src/db/database.cpp` uses hand-written string scanning rather than a full JSON parser; escaped quotes and backslashes are not safely handled. Search's content-type filter condition currently has no effect.
8. **CDN is not deployed.** `demonriel56/nebulahub-cdn` exists but is empty; GitHub Pages is not yet proven to serve the manifest. The URL in `src/nebula.h` is configured for that host, but that alone does not publish it.

## Safe changes made on this branch

- Corrected the typo in the regular-font URI in `src/nebula.h`.
- Removed the accidentally committed `.bash_history` file from this branch.

## Required work before a usable PS4 release

- Restore and verify PS4 networking with the correct Orbis networking/HTTP/TLS APIs and required linker/runtime setup.
- Restore actual font rendering (or implement and test a working alternative).
- Wire all screen navigation and actions; add error/loading states.
- Implement a supported package installation handoff and verify avatar/theme package formats and compatibility.
- Replace fragile JSON parsing and fix filtering.
- Make the manifest generator validate actual remote files, distinguish individual items from packs, and emit accurate counts.
- Deploy and verify the CDN/Pages URL and all manifest/download URLs.
- Repair the GitHub Actions build from a known-good OpenOrbis packaging recipe: compile, create FSELF, generate binary `param.sfo`, create GP4, build PKG, and upload the PKG artifact.
- Run CI and inspect logs/artifacts, then test install and app behavior on a PS4 running the user's GoldHEN setup.

## Important

Do not install a generated ELF or an unverified PKG on the console. Do not describe this project as ready until a PKG is produced by CI, its contents are verified, and the app is tested on PS4 hardware.
