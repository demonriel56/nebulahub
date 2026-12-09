// NEBULA HUB — Fetcher implementation
//
// NETWORKING IS TEMPORARILY STUBBED OUT.
// create-eboot (the PS4 signing tool in this exact toolchain image)
// fails with "Failed to build FSELF: EOF" once the app links against
// too many PS4 system libraries at once — confirmed directly by a
// controlled test: a minimal 3-library build succeeds, our real app's
// 13-library build does not. Removing SDL2 audio (never used) and the
// 5 networking libraries (SceNet, SceNetCtl, SceAudioOut, SceHttp,
// SceSsl) gets this build working. The real, correct long-term fix is
// loading these as separate PRX modules at runtime instead of static
// linking all of them in at once — that's follow-up work, not done
// here. Until then, every network call below returns failure cleanly
// so the rest of the app (UI, library browsing, download queue UI)
// still works correctly; only an actual download attempt fails, with
// a clear error message rather than a crash.

#include "fetcher.h"
#include <orbis/libkernel.h>

#include <cstring>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

#define HTTP_BUF   (256 * 1024)   // 256 KB read buffer
#define THUMB_DIR  "/data/NEBULAHUB/cache/thumbs/"

// ─────────────────────────────────────────────
//  Init / teardown
// ─────────────────────────────────────────────

Fetcher::Fetcher() {
    initNet();
    worker_ = std::thread([this]{ workerLoop(); });
}

Fetcher::~Fetcher() {
    running_ = false;
    if (worker_.joinable()) worker_.join();

    // Async requests use this Fetcher and may post callbacks that reference
    // the database. Join them before the Fetcher (and then Database) dies.
    std::vector<std::thread> threads;
    {
        std::lock_guard<std::mutex> lk(asyncMu_);
        threads.swap(asyncThreads_);
    }
    for (auto& thread : threads)
        if (thread.joinable()) thread.join();

    freeNet();
}

void Fetcher::initNet() {
    // Stubbed — see the file-level note above.
}

void Fetcher::freeNet() {
    // Stubbed — see the file-level note above.
}

// ─────────────────────────────────────────────
//  HTTP helpers
// ─────────────────────────────────────────────

bool Fetcher::httpGet(const std::string& url, std::string& body, std::string* errOut) {
    (void)url; (void)body;
    if (errOut) *errOut = "networking not available in this build";
    return false;
}

bool Fetcher::httpDownload(DownloadJob& job) {
    job.errorMsg = "networking not available in this build";
    return false;
}

// ─────────────────────────────────────────────
//  Worker loop
// ─────────────────────────────────────────────

void Fetcher::workerLoop() {
    // Ensure download dirs exist
    mkdir(DOWNLOAD_DIR, 0755);
    mkdir(THUMB_DIR,    0755);

    while (running_) {
        DownloadJob activeJob;
        bool foundJob = false;
        {
            std::lock_guard<std::mutex> lk(qMu_);
            for (auto& job : queue_) {
                if (job.state == InstallState::Queued && !job.paused) {
                    job.state = InstallState::Downloading;
                    activeJob = job;
                    foundJob = true;
                    break;
                }
            }
        }

        if (!foundJob) { sceKernelUsleep(100000); continue; }

        // Work on a private copy: cancel() may erase queue_ entries while
        // the network operation is in progress.
        bool ok = httpDownload(activeJob);

        std::lock_guard<std::mutex> lk(qMu_);
        for (auto& job : queue_) {
            if (job.id == activeJob.id && job.url == activeJob.url) {
                job.state = ok ? InstallState::Done : InstallState::Error;
                job.bytesDown = activeJob.bytesDown;
                job.speedBps = ok ? activeJob.speedBps : 0.f;
                job.errorMsg = activeJob.errorMsg;
                break;
            }
        }
    }
}

// ─────────────────────────────────────────────
//  Public API
// ─────────────────────────────────────────────

void Fetcher::setManifestUrl(const std::string& url) { manifestUrl_ = url; }

void Fetcher::fetchManifestAsync(std::function<void(bool)> cb) {
    std::lock_guard<std::mutex> lk(asyncMu_);
    asyncThreads_.emplace_back([this, cb]{
        std::string body;
        bool ok = httpGet(manifestUrl_, body);
        if (ok) {
            std::lock_guard<std::mutex> cacheLock(manifestMu_);
            manifestCache_ = body;
        }
        std::lock_guard<std::mutex> callbackLock(callbackMu_);
        callbacks_.push_back([cb, ok]{ cb(ok); });
    });
}

std::string Fetcher::getManifest() const {
    std::lock_guard<std::mutex> lk(manifestMu_);
    return manifestCache_;
}

void Fetcher::pumpCallbacks() {
    std::vector<std::function<void()>> pending;
    {
        std::lock_guard<std::mutex> lk(callbackMu_);
        pending.swap(callbacks_);
    }
    for (auto& callback : pending) if (callback) callback();
}

void Fetcher::fetchThumbAsync(const std::string& url,
                              const std::string& cacheKey,
                              std::function<void(std::string)> onPathReady) {
    std::string cachePath = std::string(THUMB_DIR) + cacheKey + ".jpg";
    // Check disk cache first. This path is called from the UI thread.
    struct stat st{};
    if (stat(cachePath.c_str(), &st) == 0 && st.st_size > 0) {
        onPathReady(cachePath);
        return;
    }
    std::lock_guard<std::mutex> lk(asyncMu_);
    asyncThreads_.emplace_back([this, url, cachePath, onPathReady]{
        std::string body;
        if (!httpGet(url, body)) return;
        std::ofstream f(cachePath, std::ios::binary);
        if (!f) return;
        f.write(body.data(), body.size());
        f.close();
        if (!f) return;
        std::lock_guard<std::mutex> callbackLock(callbackMu_);
        callbacks_.push_back([onPathReady, cachePath]{ onPathReady(cachePath); });
    });
}

void Fetcher::enqueue(DownloadJob job) {
    std::lock_guard<std::mutex> lk(qMu_);
    // Avoid duplicate
    for (auto& j : queue_)
        if (j.id == job.id && j.url == job.url) return;
    queue_.push_back(std::move(job));
}

void Fetcher::pause(const std::string& id) {
    std::lock_guard<std::mutex> lk(qMu_);
    for (auto& j : queue_) if (j.id == id) j.paused = true;
}

void Fetcher::resume(const std::string& id) {
    std::lock_guard<std::mutex> lk(qMu_);
    for (auto& j : queue_) {
        if (j.id == id) {
            j.paused = false;
            if (j.state == InstallState::Error) j.state = InstallState::Queued;
        }
    }
}

void Fetcher::cancel(const std::string& id) {
    std::lock_guard<std::mutex> lk(qMu_);
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
        [&id](const DownloadJob& j){ return j.id == id; }), queue_.end());
}

void Fetcher::retry(const std::string& id) {
    std::lock_guard<std::mutex> lk(qMu_);
    for (auto& j : queue_) {
        if (j.id == id && j.state == InstallState::Error) {
            j.state = InstallState::Queued;
            j.bytesDown = 0;
            j.errorMsg.clear();
        }
    }
}

std::vector<DownloadJob> Fetcher::queueSnapshot() {
    std::lock_guard<std::mutex> lk(qMu_);
    return queue_;
}

bool Fetcher::isDownloading() const {
    std::lock_guard<std::mutex> lk(qMu_);
    for (auto& j : queue_)
        if (j.state == InstallState::Downloading) return true;
    return false;
}

int Fetcher::activeCount() const {
    std::lock_guard<std::mutex> lk(qMu_);
    int n = 0;
    for (auto& j : queue_)
        if (j.state == InstallState::Downloading || j.state == InstallState::Queued) ++n;
    return n;
}
