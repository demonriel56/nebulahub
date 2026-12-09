# NEBULA HUB — audit and repair status

Audit target: `demonriel56/nebulahub`, repair branch `repair/build-pipeline`, compared with upstream `YamatoXSF/nebulahub`.
Audit date: 2026-12-09.

## Current result

**Build verified**

GitHub Actions run [48393932718](https://github.com/demonriel56/nebulahub/actions/runs/48393932718) completed successfully on commit `08faf3f0d8238351b7ee61d2fb66be2480009862`.

- The workflow compiled the PS4 ELF, created FSELF, generated binary `param.sfo`, generated GP4, built the PKG, ran `PkgTool.Core pkg_validate`, checked package metadata entries, generated a checksum, and uploaded the artifact.
- Artifact: `nebulahub-pkg`, ID `16327859684`, 6,021,783 bytes compressed.
- PKG: `IV0000-NEBU00001_00-NEBULAHUB0000001.pkg`, 6,619,136 bytes.
- SHA-256: `c96313dffd074f1db94c56cf9c8d331b73a6f74385cea92abb7e42fe6a73dbf2`. The included checksum file was independently checked against the downloaded PKG.
- The package includes the app executable, SFO, 512×512 icon, background image, and bundled manifest.

**Important:** this verifies compilation and PKG structure/integrity only. It does not prove the app launches or behaves correctly on a PS4. Do not install it on the console yet.

## Confirmed implemented (static review + CI build)

- Home tiles, library selection, item preview, favorites, downloads, settings, and back navigation are wired.
- Text is rendered with a bundled public-domain bitmap font; no FreeType runtime dependency.
- DualShock 4 button masks now match OpenOrbis definitions.
- Search has a controller-driven on-screen keyboard.
- The database parser accepts the pretty-printed manifest format; the content-type filter works.
- Local JSON serialization escapes quotes, backslashes, and common control characters.
- On first launch, the app attempts to seed the writable database from the manifest bundled in the PKG using both `/app0/` and `app0:/` path forms.
- SDL startup checks now stop cleanly if video initialization, window creation, renderer creation, or logical-size setup fails; controller reads clear input state if the pad handle/read is invalid.
- Preview watches completed download jobs and hands completed files to the staging routines. Failed preview downloads can be retried.
- Avatar files can be copied to `/data/AVATARS/`; bulk avatar PKGs and split theme PKGs are staged in `/data/pkg/` for manual installation.
- The CDN repository contains the corrected manifest (4 avatar-pack records, 21 theme records); its GitHub Pages build/deploy run [48393746149](https://github.com/demonriel56/nebulahub-cdn/actions/runs/48393746149) succeeded. The live URL still needs a direct console/browser check.

## Remaining blockers

1. **Networking is still disabled.** `src/net/fetcher.cpp` has empty `initNet()`/`freeNet()`; `httpGet()` and `httpDownload()` return failure. Therefore live manifest refresh, thumbnails, and content downloads do not work. Offline browsing can use the bundled manifest, but it cannot fetch new content.
2. **Package installation is manual.** The app stages PKGs but does not invoke GoldHEN's installer. The user must use GoldHEN Package Installer. The app must never report a PKG as installed merely because it was copied.
3. **PS4 runtime is untested.** No hardware test has confirmed startup, controller input, the `/app0/` manifest path, writable storage, or screen rendering on the target console.
4. **PS4 service initialization is not fully checked.** `sceUserServiceInitialize`, `scePadInit`, and `sceUserServiceGetInitialUser` return values are not yet validated. SDL/window/renderer and controller-read guards have been added, but they still need hardware verification.
5. **JSON parser remains custom.** It handles the current manifest shape and common string escapes, but Unicode escape sequences and unusual nested JSON cases need tests.
6. **Manifest generator is heuristic.** `scripts/gen_manifest.py` scrapes Archive.org HTML using narrow filename patterns. The manifest currently has four bulk avatar-pack records and 21 theme records; pack-content counts must not be presented as individual manifest-record counts. Individual avatar extraction remains future work.
7. **Download lifecycle needs more testing.** Queue cancellation, pause/resume, partial-file cleanup, and thread shutdown have not been exercised with a real HTTP implementation.
8. **No release test on the user's console.** The final PKG must be installed and launched on the PS4 Slim with firmware 13.04 and GoldHEN 2.4b18.12 before it can be called ready.

## Next work

- Implement and test PS4 networking/TLS, or explicitly scope the app as an offline catalogue with a supported local import path.
- Add runtime initialization checks and tests for the shipped manifest parser/serializer.
- Verify manual staging and the split-theme installation order with GoldHEN Package Installer.
- Test installation, launch, offline browsing, controller navigation, and storage on the target PS4.
- Keep changes on `repair/build-pipeline` until hardware validation; do not merge to `main` yet.

## Safety

The current CI artifact is a successfully built PKG, **not a hardware-verified release**. Do not install it until the remaining runtime and hardware checks are complete.
