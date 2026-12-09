# ✦ NEBULA HUB

**A native PS4 homebrew catalog for avatars and themes**
Offline catalog browsing · DualShock 4 navigation · GoldHEN package staging

---

## What it is

NEBULA HUB is a native PS4 homebrew application (`.pkg`) for jailbroken PS4 consoles.
The current seed catalog is bundled inside the PKG so it can be browsed offline. It contains
4 bulk avatar-pack records and 21 theme PKG-pair records. The UI supports category browsing,
search, favorites, and a download queue. **Important: HTTP/HTTPS networking is still stubbed in
the current source, so remote refreshes and content downloads do not work yet.** Package files
that are staged by the app require manual installation through GoldHEN Package Installer.

---

## Content sources

| Source | Content | Count |
|---|---|---|
| `archive.org/ps4-jb-avatars` | Bulk avatar FPKG packs | 4 pack records in the current manifest |
| `archive.org/ps4-permanent-themes-repository` | Split theme PKG pairs | 21 theme records in the current manifest |

---

## BUILD ON MOBILE — Step by Step (GitHub Actions, no PC needed)

This is the **recommended path** if you're on Android.

### Step 1 — Fork / create the repo

1. Open [github.com](https://github.com) in your phone browser
2. Sign in or create a free account
3. Tap **+** (top right) → **New repository**
4. Name it `nebulahub`
5. Set it to **Public**
6. Tap **Create repository**

### Step 2 — Upload the project files

1. On GitHub, tap **Add file** → **Upload files**
2. Upload this entire zip contents (you can upload the zip itself or extract first)
   - On Android: use **Files by Google** or **ZArchiver** to extract, then upload the folder contents
3. Tap **Commit changes**

   Alternatively use **GitHub Mobile** app (free on Play Store):
   - Open the repo → tap Files tab → upload

### Step 3 — Trigger the build

1. In your repo, tap the **Actions** tab
2. If you see "I understand my workflows…" — tap **Enable**
3. Tap **Build NEBULA HUB PKG** in the left sidebar
4. Tap **Run workflow** → **Run workflow** (green button)
5. Wait 3–8 minutes

### Step 4 — Download your PKG

1. Once the build goes green (✅), tap it
2. Scroll to **Artifacts** at the bottom
3. Tap **nebulahub-pkg**
4. It downloads as a `.zip` — extract it to get `IV0000-NEBU00001_00-NEBULAHUB0000001.pkg`

### Step 5 — Install on PS4

**Option A — USB**
1. Format a USB drive as exFAT on your phone/PC
2. Create folder: `PS4/UPDATE/` (or just root)
3. Copy `IV0000-NEBU00001_00-NEBULAHUB0000001.pkg` to the USB root
4. Plug into PS4
5. GoldHEN → **Package Installer** → select the PKG → install

**Option B — Network (Remote PKG Install)**
1. On PS4, go to **Settings** → **Remote Play Connection Settings** (or use GoldHEN's built-in HTTP)
2. Use **Direct Package Installer** on your phone to send the PKG over WiFi
   - App: [github.com/devcrono/DirectPackageInstaller](https://github.com/devcrono/DirectPackageInstaller) (Android build available)

---

## CUSTOMIZE THE MANIFEST URL

The CDN URL is already configured for this repository. Only change it if you host your own manifest. The current values are:

```cpp
#define MANIFEST_URL "https://demonriel56.github.io/nebulahub-cdn/manifest.json"
#define CDN_BASE     "https://demonriel56.github.io/nebulahub-cdn"
```



**To use a separate CDN:**

1. Create a public repo called `nebulahub-cdn` and enable GitHub Pages from its main branch/root.
2. Upload `manifest.json` to the repository root.
3. Set `MANIFEST_URL` and `CDN_BASE` in `src/nebula.h` to that Pages URL.
4. Regenerate the manifest with additional valid entries:
   ```bash
   python3 scripts/gen_manifest.py --output manifest/manifest.json
   ```
   Then upload the new `manifest.json` to `nebulahub-cdn`

---

## USING THE APP

| Button | Action |
|---|---|
| D-Pad | Navigate |
| ✕ | Select / confirm |
| ○ | Back |
| △ | Favorite / unfavorite |
| □ | Jump to search |
| L1 / R1 | Filter tabs (in search) |
| OPTIONS | Back / quit |

**Avatar workflow:**
1. Avatars → choose a pack or avatar → preview.
2. The app can stage a bulk avatar PKG in `/data/pkg/` or copy an individual `.xavatar` to `/data/AVATARS/`.
3. Bulk PKGs must be installed manually through GoldHEN Package Installer; individual avatars are applied with a compatible Avatar Changer.

**Network status:** HTTPS manifest and file downloads are implemented in the current branch. They still require testing on a real PS4.

**Theme workflow:**
1. Themes → choose a theme → preview.
2. The two split PKG parts are staged in `/data/pkg/`.
3. Install both parts manually with GoldHEN Package Installer, then choose the theme in **Settings → Themes**.

**Current limitation:** the app does not invoke GoldHEN's installer automatically.

---

## FILE STRUCTURE

```
nebulahub/
├── src/
│   ├── main.cpp                 ← entry point
│   ├── nebula.h                 ← constants / palette / defines
│   ├── db/
│   │   ├── database.h/cpp       ← content database + JSON parser
│   ├── net/
│   │   ├── fetcher.h/cpp        ← HTTP client + download queue
│   ├── input/
│   │   ├── controller.h/cpp     ← DualShock 4 input
│   ├── install/
│   │   ├── installer.h/cpp      ← avatar + theme PKG install
│   └── ui/
│       ├── renderer.h/cpp       ← SDL2 render wrapper
│       └── screens.h/cpp        ← all 8 screens
├── sce_sys/
│   └── param.sfo.txt            ← source descriptor; binary SFO is generated by CI
├── assets/                     ← optional runtime assets
├── manifest/
│   └── manifest.json            ← seed content database (25 entries)
├── scripts/
│   └── gen_manifest.py          ← discover theme PKG pairs from archive.org
├── .github/workflows/
│   └── build.yml                ← GitHub Actions auto-build
├── Makefile                     ← local build (OpenOrbis)
└── README.md                    ← this file
```

---

## TROUBLESHOOTING

| Problem | Fix |
|---|---|
| Build fails: `clang not found` | Actions runner installs it — wait for step 2 to complete |
| Build fails: `PkgTool.Core not found` | Check the OpenOrbis toolchain Docker image used by the Actions workflow |
| PKG installs but app crashes on launch | Missing SDL2 stubs in toolchain — ensure OpenOrbis release has SDL2_stub |
| App shows an empty catalog | Confirm the bundled manifest is present in the PKG and the app can read `/app0/manifest/manifest.json` |
| Download fails on PS4 | Check the PS4 internet connection and retry; the network client has not yet been hardware-tested |
| Avatar doesn't appear in Avatar Changer | Avatar Changer (LAPY20015) must be installed separately |
| Theme doesn't appear in Settings | PKG install may still be running — wait 60s and check |

---

## ADDING MORE CONTENT

Run the manifest generator to discover theme PKG pairs from the Archive.org directory listing:

```bash
python3 scripts/gen_manifest.py --output manifest/manifest.json
```

Upload the new manifest to your `nebulahub-cdn` repo — no PKG rebuild needed.
The app now includes a native PS4 HTTPS client for the remote manifest, previews and downloads. A successful PKG build is not proof of successful runtime networking; test it on PS4 hardware.


## Current development status

- GitHub Actions has produced a 6.4 MB PKG and passed OpenOrbis package validation on the repair branch.
- The app's bundled manifest path now uses the PS4 /app0/ mount, and the build creates a 512×512, 24-bit icon0.png.
- Native PS4 HTTPS support now fetches the remote manifest, previews and downloads; the network path compiles and packages successfully but still needs real-console runtime testing. Avatar/theme files are staged for manual installation through GoldHEN.
- The current catalog snapshot has 4 avatar-pack records and 21 theme records; the larger item totals previously shown were misleading.
- No successful launch or download has been tested on PS4 hardware. Do not treat the current artifact as a finished release.
