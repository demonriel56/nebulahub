# NEBULA HUB — audit and repair status

Audit target: `demonriel56/nebulahub`, repair branch `repair/build-pipeline`, compared with upstream `YamatoXSF/nebulahub`.
Audit date: 2026-12-09.

## Current result

The project has a GitHub Actions workflow and a Makefile recipe intended to create and validate a PS4 PKG. The workflow now includes `repair/build-pipeline` as a push trigger. **This recipe has not yet completed a successful build in this branch; no installable PKG is verified.** Do not install anything on the console until CI creates and validates the artifact.

## Confirmed working source areas (static review only)

- The home screen navigation is implemented for the six main tiles and the renderer has a bitmap-font text implementation. Earlier audit notes saying the renderer and home selection were empty stubs were incorrect; this file supersedes those claims.
- The database search content-type filter is now applied.
- Local database serialization now escapes quotes, backslashes, and common control characters.
- The first-launch bundled manifest path now uses `/app0/manifest/manifest.json`.
- The build generates a 512×512, 24-bit `icon0.png`.
- Preview screen now watches completed download jobs and stages files; retry from the preview screen re-queues failed jobs. Staging is manual, not an automatic GoldHEN install.
- The CDN repository contains a manifest, and its GitHub Pages build and deploy jobs completed successfully. The live URL and individual download links still need runtime checks. The current manifest contains 4 avatar-pack records and 21 theme records; its earlier 1,100/1,500 metadata was inaccurate and is being corrected.

## Confirmed blockers

1. **Networking is deliberately stubbed.** `src/net/fetcher.cpp`: `initNet()` and `freeNet()` are empty; `httpGet()` and `httpDownload()` always fail. Remote manifest refresh, thumbnails, and downloads therefore cannot work.
2. **Installer does not install packages.** `Installer::launchPkgInstall()` only checks whether a file exists. Theme parts are copied to `/data/pkg/`, but no GoldHEN/Orbis install handoff is invoked. The avatar-pack path reports success after a file-existence check without first copying the downloaded pack into the watched directory. UI messages must not claim installation has started.
3. **Database JSON serialization is unsafe.** `serializeJson()` writes names, URLs, paths, sources, and tags without escaping quotes, backslashes, or control characters. A name or path containing these characters can corrupt the local database. The parser is also a small hand-written parser rather than a full JSON implementation.
4. **Build pipeline remains unverified.** The workflow downloads and builds OpenOrbis helper tools, runs the Makefile in the OpenOrbis Docker image, generates `param.sfo`, assembles a GP4/PKG, validates package entries, and uploads an artifact. Tool versions, helper build paths, SFO commands, and GP4/PKG commands must be proven by a successful CI run.
5. **Manifest generation is heuristic.** `scripts/gen_manifest.py` scrapes archive.org HTML using a narrow filename pattern, pairs theme files only when names end in `_1.pkg` and `_2.pkg`, and emits four bulk avatar-pack entries rather than individual avatar entries. Reported avatar totals describe pack contents, not individual manifest records.
6. **Runtime startup needs validation.** `main.cpp` does not check SDL/window/renderer/controller initialization failures. The seed path has been corrected to `/app0/manifest/manifest.json`, consistent with OpenOrbis package filesystem conventions, but still needs hardware verification.
7. **No PS4 hardware test.** Successful compilation alone will not prove the application launches, reads the bundled manifest, receives controller input, accesses storage, or handles downloads/install handoff on the user's firmware/GoldHEN setup.

## Changes made on this branch

- Corrected the regular-font URI typo in `src/nebula.h`.
- Removed the accidentally committed `.bash_history` file from this branch.
- Fixed the content-type filter in `Database::search()`.
- Added the audit/repair notes in this file.

## Required work before release

- Run the current Actions workflow on this branch and fix every build/package error based on the actual logs, not guessed commands.
- Implement and test PS4 HTTP(S) networking, including TLS, manifest fetch, download streaming, cancellation, and error reporting.
- Fix JSON escaping/serialization and add tests against the shipped manifest plus strings containing quotes, slashes, and control characters.
- Correct package-install behavior: either implement a verified GoldHEN-compatible handoff or clearly download/copy packages for manual installation without claiming automatic installation. Validate avatar format and theme split-PKG pairing.
- Make the manifest generator validate real remote objects and report accurate record counts/sizes.
- Verify app filesystem paths and all initialization calls on PS4.
- Test the final PKG on the target PS4 before calling it ready.

## Safety

No package from this project should be installed on the console until a successful CI artifact is inspected and the runtime behavior is verified. Keep changes on this repair branch until the release is validated.
