# NEBULA HUB — audit and repair status

Audit target: `demonriel56/nebulahub`, repair branch `repair/build-pipeline`, compared with upstream `YamatoXSF/nebulahub`.
Audit date: 2026-12-09.

## Current result

<badge>Build verified</badge>

GitHub Actions run [48393681411](https://github.com/demonriel56/nebulahub/actions/runs/48393681411) completed successfully on commit `7c5bdbd74daf979af1e7c3efb812b7c6f1fa16a2`.

- The workflow compiled the PS4 ELF, created FSELF, generated binary `param.sfo`, generated GP4, built the PKG, ran `PkgTool.Core pkg_validate`, checked package metadata entries, generated a checksum, and uploaded the artifact.
- Artifact: `nebulahub-pkg`, ID `16327653837`, approximately 6.0 MB compressed.
- PKG: `IV0000-NEBU00001_00-NEBULAHUB0000001.pkg`, approximately 6.4 MB.
- SHA-256: `4659e835e8b0e3ec6985051ecca6a043e942c278c7ac48b82b5b65842ff69ae7`. The included checksum file was independently checked against the downloaded PKG.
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
- Preview watches completed download jobs and hands completed files to the staging routines. Failed preview downloads can be retried.
- Avatar files can be copied to `/data/AVATARS/`; bulk avatar PKGs and split theme PKGs are staged in `/data/pkg/` for manual installation.
- The CDN repository contains a manifest and its GitHub Pages build/deploy workflow succeeded.

## Remaining blockers

1. **Networking is still disabled.** `src/net/fetcher.cpp` has empty `initNet()`/`freeNet()`; `httpGet()` and `httpDownload()` return failure. Therefore live manifest refresh, thumbnails, and content downloads do not work. Offline browsing can use the bundled manifest, but it cannot fetch new content.
2. **Package installation is manual.** The app stages PKGs but does not invoke GoldHEN's installer. The user must use GoldHEN Package Installer. The app must never report a PKG as installed merely because it was copied.
3. **PS4 runtime is untested.** No hardware test has confirmed startup, controller input, the `/app0/` manifest path, writable storage, or screen rendering on the target console.
4. **Initialization error handling is incomplete.** `main.cpp` should check SDL, window, renderer, and controller initialization and show a recoverable error rather than continue with invalid handles.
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
