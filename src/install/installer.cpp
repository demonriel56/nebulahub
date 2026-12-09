// NEBULA HUB — Installer
// Avatar path: copy xavatar → /data/AVATARS/
// Theme path:  copy PKGs → /data/pkg/ for GoldHEN's own PKG installer to pick up

#include "installer.h"

#include <orbis/SystemService.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>

#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

Installer::Installer(OrbisUserServiceUserId userId) : userId_(userId) {
    ensureDir(AVATAR_DEST);
    ensureDir(PKG_INSTALL_DIR);
}

void Installer::ensureDir(const std::string& path) {
    mkdir(path.c_str(), 0755);
}

bool Installer::copyFile(const std::string& src, const std::string& dst) {
    FILE* fin  = fopen(src.c_str(), "rb");
    if (!fin) return false;
    FILE* fout = fopen(dst.c_str(), "wb");
    if (!fout) { fclose(fin); return false; }

    char buf[64 * 1024];
    size_t n;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof(buf), fin)) > 0) {
        if (fwrite(buf, 1, n, fout) != n) { ok = false; break; }
    }
    if (ferror(fin)) ok = false;
    if (fflush(fout) != 0) ok = false;
    if (fclose(fin) != 0) ok = false;
    if (fclose(fout) != 0) ok = false;
    if (!ok) unlink(dst.c_str());
    return ok;
}

// ─────────────────────────────────────────────
//  Avatar install
// ─────────────────────────────────────────────

bool Installer::installAvatar(const ContentEntry& entry,
                               std::function<void(bool,std::string)> cb) {
    if (entry.localPath.empty()) {
        cb(false, "File not downloaded");
        return false;
    }

    if (entry.fileFormat == "xavatar_fpkg") {
        // Stage the bulk package for GoldHEN's manual Package Installer.
        std::string staged = std::string(PKG_INSTALL_DIR) + entry.id + ".pkg";
        bool ok = stagePkgForManualInstall(entry.localPath, staged);
        if (ok) {
            notify("NEBULA HUB",
                   "Avatar PKG copied to /data/pkg. Install it with GoldHEN Package Installer, then apply it in Avatar Changer.");
            cb(true, staged);
        } else {
            cb(false, "Could not copy avatar PKG to /data/pkg");
        }
        return ok;
    }

    // Single .xavatar file → copy to /data/AVATARS/
    std::string filename = entry.id + ".xavatar";
    std::string dst = std::string(AVATAR_DEST) + filename;
    bool ok = copyFile(entry.localPath, dst);
    if (ok) {
        notify("NEBULA HUB",
               std::string("Avatar ready! Open Avatar Changer to apply ") + entry.name);
        cb(true, dst);
    } else {
        cb(false, "Copy failed");
    }
    return ok;
}

// ─────────────────────────────────────────────
//  Theme install
// ─────────────────────────────────────────────

bool Installer::installTheme(const ContentEntry& entry,
                              std::function<void(bool,std::string)> cb) {
    // Themes come as _1 (stub) + _2 (payload) pair
    // Both must be in /data/pkg/ before triggering install
    if (entry.localStubPath.empty() || entry.localPayloadPath.empty()) {
        cb(false, "Files not downloaded");
        return false;
    }

    // Copy to pkg dir with correct names
    std::string stub    = std::string(PKG_INSTALL_DIR) + entry.id + "_1.pkg";
    std::string payload = std::string(PKG_INSTALL_DIR) + entry.id + "_2.pkg";

    if (!copyFile(entry.localStubPath, stub) ||
        !copyFile(entry.localPayloadPath, payload)) {
        unlink(stub.c_str());
        unlink(payload.c_str());
        cb(false, "Copy to pkg dir failed");
        return false;
    }

    struct stat stubStat{}, payloadStat{};
    if (stat(stub.c_str(), &stubStat) != 0 || stubStat.st_size <= 0 ||
        stat(payload.c_str(), &payloadStat) != 0 || payloadStat.st_size <= 0) {
        unlink(stub.c_str());
        unlink(payload.c_str());
        cb(false, "Staged theme files are missing or empty");
        return false;
    }

    // The app cannot silently invoke GoldHEN's installer. Leave both
    // files staged and tell the user to install them manually.
    notify("NEBULA HUB",
           std::string("Theme files copied to /data/pkg: ") + entry.name +
           ". Install the _1 and _2 packages with GoldHEN Package Installer, then choose it in Settings > Themes.");
    cb(true, stub + "|" + payload);
    return true;
}

// ─────────────────────────────────────────────
//  PKG staging for GoldHEN's manual Package Installer
// ─────────────────────────────────────────────

bool Installer::stagePkgForManualInstall(const std::string& src,
                                          const std::string& dst) {
    return copyFile(src, dst);
}

bool Installer::isPkgInstallPending(const std::string& contentId) {
    // Check if file still exists in pkg dir (rough heuristic)
    std::string p = std::string(PKG_INSTALL_DIR) + contentId + "_1.pkg";
    struct stat st{};
    return stat(p.c_str(), &st) == 0;
}

// ─────────────────────────────────────────────
//  Notification
// ─────────────────────────────────────────────

void Installer::notify(const std::string& title, const std::string& msg) {
    // A real PS4 on-screen toast notification needs a verified SDK call
    // we don't have yet — this logs to klog/stdout instead, which is
    // visible over a debug network console. Swap in the real
    // notification API once it's confirmed against the actual SDK.
    printf("[NEBULA HUB] %s: %s\n", title.c_str(), msg.c_str());
}
