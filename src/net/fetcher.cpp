// NEBULA HUB — PS4 native HTTP fetcher
//
// Uses the OpenOrbis net_http sample's supported initialization sequence:
// load SceNet/SceHttp/SceSsl, initialize the network pool, SSL and HTTP,
// then create a short-lived request for each HTTPS transfer.

#include "fetcher.h"

#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Http.h>
#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#define HTTP_BUF       (64 * 1024)
#define HTTP_BODY_MAX  (32 * 1024 * 1024)
#define NET_POOL_SIZE  (64 * 1024)
#define THUMB_DIR      "/data/NEBULAHUB/cache/thumbs/"

namespace {

struct HttpRequest {
    int templateId = -1;
    int connectionId = -1;
    int requestId = -1;
};

bool startGet(int httpCtx, const std::string& url, HttpRequest& h, std::string* err) {
    if (url.empty() || (url.compare(0, 8, "https://") != 0 &&
                        url.compare(0, 7, "http://") != 0)) {
        if (err) *err = "unsupported URL (HTTP/HTTPS required)";
        return false;
    }

    h.templateId = sceHttpCreateTemplate(
        httpCtx, "NEBULA HUB/1.0 (PlayStation 4)", ORBIS_HTTP_VERSION_1_1, 1);
    if (h.templateId < 0) {
        if (err) *err = "sceHttpCreateTemplate failed";
        return false;
    }

    // These timeouts apply to the template and prevent a dead server from
    // keeping the app's worker thread blocked indefinitely.
    sceHttpSetResolveTimeOut(h.templateId, 20 * 1000 * 1000);
    sceHttpSetConnectTimeOut(h.templateId, 20 * 1000 * 1000);
    sceHttpSetSendTimeOut(h.templateId, 30 * 1000 * 1000);

    h.connectionId = sceHttpCreateConnectionWithURL(h.templateId, url.c_str(), true);
    if (h.connectionId < 0) {
        if (err) *err = "sceHttpCreateConnectionWithURL failed";
        return false;
    }

    h.requestId = sceHttpCreateRequestWithURL(
        h.connectionId, ORBIS_METHOD_GET, url.c_str(), 0);
    if (h.requestId < 0) {
        if (err) *err = "sceHttpCreateRequestWithURL failed";
        return false;
    }

    const int sent = sceHttpSendRequest(h.requestId, nullptr, 0);
    if (sent < 0) {
        if (err) *err = "sceHttpSendRequest failed";
        return false;
    }

    int32_t status = 0;
    if (sceHttpGetStatusCode(h.requestId, &status) < 0) {
        if (err) *err = "could not read HTTP status";
        return false;
    }
    if (status < 200 || status >= 300) {
        if (err) {
            std::ostringstream msg;
            msg << "HTTP response " << status;
            *err = msg.str();
        }
        return false;
    }
    return true;
}

void closeGet(HttpRequest& h) {
    if (h.requestId >= 0) {
        sceHttpDeleteRequest(h.requestId);
        h.requestId = -1;
    }
    if (h.connectionId >= 0) {
        sceHttpDeleteConnection(h.connectionId);
        h.connectionId = -1;
    }
    if (h.templateId >= 0) {
        sceHttpDeleteTemplate(h.templateId);
        h.templateId = -1;
    }
}

bool responseLength(int requestId, uint64_t& length) {
    int32_t type = ORBIS_HTTP_CONTENTLEN_NOT_FOUND;
    size_t value = 0;
    if (sceHttpGetResponseContentLength(requestId, &type, &value) < 0 ||
        type != ORBIS_HTTP_CONTENTLEN_EXIST) {
        length = 0;
        return false;
    }
    length = static_cast<uint64_t>(value);
    return true;
}

} // namespace

Fetcher::Fetcher() {
    initNet();
    worker_ = std::thread([this]{ workerLoop(); });
}

Fetcher::~Fetcher() {
    running_ = false;
    if (worker_.joinable()) worker_.join();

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
    // Load the same internal system modules used by OpenOrbis' net_http sample.
    const int netModule = static_cast<int>(
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET));
    const int httpModule = static_cast<int>(
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP));
    const int sslModule = static_cast<int>(
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL));

    if (netModule < 0 || httpModule < 0 || sslModule < 0) {
        printf("[NEBULA HUB] Could not load PS4 network modules\n");
        return;
    }

    const int netResult = sceNetInit();
    if (netResult < 0) {
        printf("[NEBULA HUB] sceNetInit failed: 0x%08X\n", netResult);
        return;
    }
    netInitialized_ = true;

    netHandle_ = sceNetPoolCreate("NebulaHubNet", NET_POOL_SIZE, 0);
    if (netHandle_ < 0) {
        printf("[NEBULA HUB] sceNetPoolCreate failed: 0x%08X\n", netHandle_);
        freeNet();
        return;
    }

    sslCtx_ = sceSslInit(SSL_POOLSIZE);
    if (sslCtx_ < 0) {
        printf("[NEBULA HUB] sceSslInit failed: 0x%08X\n", sslCtx_);
        freeNet();
        return;
    }

    httpCtx_ = sceHttpInit(netHandle_, sslCtx_, LIBHTTP_POOLSIZE);
    if (httpCtx_ < 0) {
        printf("[NEBULA HUB] sceHttpInit failed: 0x%08X\n", httpCtx_);
        freeNet();
        return;
    }

    printf("[NEBULA HUB] HTTPS networking initialized\n");
}

void Fetcher::freeNet() {
    std::lock_guard<std::mutex> lk(httpMu_);
    if (httpCtx_ >= 0) {
        sceHttpTerm(httpCtx_);
        httpCtx_ = -1;
    }
    if (sslCtx_ >= 0) {
        sceSslTerm();
        sslCtx_ = -1;
    }
    if (netHandle_ >= 0) {
        sceNetPoolDestroy(netHandle_);
        netHandle_ = -1;
    }
    if (netInitialized_) {
        sceNetTerm();
        netInitialized_ = false;
    }
}

bool Fetcher::httpGet(const std::string& url, std::string& body, std::string* errOut) {
    std::lock_guard<std::mutex> lk(httpMu_);
    body.clear();

    if (httpCtx_ < 0) {
        if (errOut) *errOut = "PS4 networking initialization failed";
        return false;
    }

    HttpRequest h;
    if (!startGet(httpCtx_, url, h, errOut)) {
        closeGet(h);
        return false;
    }

    uint64_t contentLength = 0;
    responseLength(h.requestId, contentLength);
    if (contentLength > HTTP_BODY_MAX) {
        if (errOut) *errOut = "HTTP response exceeds 32 MB limit";
        closeGet(h);
        return false;
    }

    std::vector<char> buffer(HTTP_BUF);
    bool ok = true;
    for (;;) {
        const int read = sceHttpReadData(h.requestId, buffer.data(),
                                         static_cast<uint32_t>(buffer.size()));
        if (read < 0) {
            if (errOut) *errOut = "sceHttpReadData failed";
            ok = false;
            break;
        }
        if (read == 0) break;
        if (body.size() + static_cast<size_t>(read) > HTTP_BODY_MAX) {
            if (errOut) *errOut = "HTTP response exceeds 32 MB limit";
            ok = false;
            break;
        }
        body.append(buffer.data(), static_cast<size_t>(read));
    }

    closeGet(h);
    if (!ok) body.clear();
    return ok;
}

bool Fetcher::httpDownload(DownloadJob& job) {
    std::lock_guard<std::mutex> lk(httpMu_);
    job.bytesDown = 0;
    job.totalBytes = 0;
    job.speedBps = 0.f;
    job.errorMsg.clear();

    if (httpCtx_ < 0) {
        job.errorMsg = "PS4 networking initialization failed";
        return false;
    }

    HttpRequest h;
    if (!startGet(httpCtx_, job.url, h, &job.errorMsg)) {
        closeGet(h);
        return false;
    }

    responseLength(h.requestId, job.totalBytes);
    FILE* out = fopen(job.destPath.c_str(), "wb");
    if (!out) {
        job.errorMsg = "could not create destination file";
        closeGet(h);
        return false;
    }

    std::vector<char> buffer(HTTP_BUF);
    const auto started = std::chrono::steady_clock::now();
    bool ok = true;

    for (;;) {
        // Observe pause/cancel requests made by the UI while this job is active.
        bool exists = false;
        bool paused = false;
        {
            std::lock_guard<std::mutex> qlk(qMu_);
            for (const auto& queued : queue_) {
                if (queued.id == job.id && queued.url == job.url) {
                    exists = true;
                    paused = queued.paused;
                    break;
                }
            }
        }
        if (!exists) {
            job.errorMsg = "download cancelled";
            ok = false;
            break;
        }
        while (paused && running_) {
            sceKernelUsleep(100000);
            std::lock_guard<std::mutex> qlk(qMu_);
            exists = false;
            for (const auto& queued : queue_) {
                if (queued.id == job.id && queued.url == job.url) {
                    exists = true;
                    paused = queued.paused;
                    break;
                }
            }
            if (!exists) break;
        }
        if (!exists || !running_) {
            job.errorMsg = "download cancelled";
            ok = false;
            break;
        }

        const int read = sceHttpReadData(h.requestId, buffer.data(),
                                         static_cast<uint32_t>(buffer.size()));
        if (read < 0) {
            job.errorMsg = "network read failed during download";
            ok = false;
            break;
        }
        if (read == 0) break;

        const size_t written = fwrite(buffer.data(), 1, static_cast<size_t>(read), out);
        if (written != static_cast<size_t>(read)) {
            job.errorMsg = "disk write failed";
            ok = false;
            break;
        }

        job.bytesDown += static_cast<uint64_t>(written);
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started).count();
        if (elapsed > 0)
            job.speedBps = static_cast<float>(job.bytesDown) * 1000.f /
                           static_cast<float>(elapsed);

        {
            std::lock_guard<std::mutex> qlk(qMu_);
            for (auto& queued : queue_) {
                if (queued.id == job.id && queued.url == job.url) {
                    queued.bytesDown = job.bytesDown;
                    queued.totalBytes = job.totalBytes;
                    queued.speedBps = job.speedBps;
                    break;
                }
            }
        }
    }

    if (fflush(out) != 0) {
        job.errorMsg = "could not flush downloaded file";
        ok = false;
    }
    if (fclose(out) != 0) {
        job.errorMsg = "could not close downloaded file";
        ok = false;
    }
    closeGet(h);

    if (ok && job.totalBytes > 0 && job.bytesDown != job.totalBytes) {
        job.errorMsg = "download ended before the expected file size";
        ok = false;
    }
    if (!ok) {
        unlink(job.destPath.c_str());
        job.speedBps = 0.f;
    }
    return ok;
}

void Fetcher::workerLoop() {
    mkdir(DATA_DIR, 0755);
    mkdir(CACHE_DIR, 0755);
    mkdir(DOWNLOAD_DIR, 0755);
    mkdir(THUMB_DIR, 0755);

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

        const bool ok = httpDownload(activeJob);
        std::lock_guard<std::mutex> lk(qMu_);
        for (auto& job : queue_) {
            if (job.id == activeJob.id && job.url == activeJob.url) {
                job.state = ok ? InstallState::Done : InstallState::Error;
                job.bytesDown = activeJob.bytesDown;
                job.totalBytes = activeJob.totalBytes;
                job.speedBps = ok ? activeJob.speedBps : 0.f;
                job.errorMsg = activeJob.errorMsg;
                break;
            }
        }
    }
}

void Fetcher::setManifestUrl(const std::string& url) { manifestUrl_ = url; }

void Fetcher::fetchManifestAsync(std::function<void(bool)> cb) {
    std::lock_guard<std::mutex> lk(asyncMu_);
    asyncThreads_.emplace_back([this, cb]{
        std::string body;
        std::string error;
        const bool ok = httpGet(manifestUrl_, body, &error);
        if (ok) {
            std::lock_guard<std::mutex> cacheLock(manifestMu_);
            manifestCache_ = body;
        } else if (!error.empty()) {
            printf("[NEBULA HUB] Manifest fetch: %s\n", error.c_str());
        }
        std::lock_guard<std::mutex> callbackLock(callbackMu_);
        callbacks_.push_back([cb, ok]{ if (cb) cb(ok); });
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
    const std::string cachePath = std::string(THUMB_DIR) + cacheKey + ".jpg";
    struct stat st{};
    if (stat(cachePath.c_str(), &st) == 0 && st.st_size > 0) {
        onPathReady(cachePath);
        return;
    }

    std::lock_guard<std::mutex> lk(asyncMu_);
    asyncThreads_.emplace_back([this, url, cachePath, onPathReady]{
        std::string body;
        if (!httpGet(url, body)) return;
        std::ofstream file(cachePath, std::ios::binary);
        if (!file) return;
        file.write(body.data(), static_cast<std::streamsize>(body.size()));
        file.close();
        if (!file) return;
        std::lock_guard<std::mutex> callbackLock(callbackMu_);
        callbacks_.push_back([onPathReady, cachePath]{
            if (onPathReady) onPathReady(cachePath);
        });
    });
}

void Fetcher::enqueue(DownloadJob job) {
    std::lock_guard<std::mutex> lk(qMu_);
    for (auto& queued : queue_)
        if (queued.id == job.id && queued.url == job.url) return;
    queue_.push_back(std::move(job));
}

void Fetcher::pause(const std::string& id) {
    std::lock_guard<std::mutex> lk(qMu_);
    for (auto& job : queue_) if (job.id == id) job.paused = true;
}

void Fetcher::resume(const std::string& id) {
    std::lock_guard<std::mutex> lk(qMu_);
    for (auto& job : queue_) {
        if (job.id == id) {
            job.paused = false;
            if (job.state == InstallState::Error) job.state = InstallState::Queued;
        }
    }
}

void Fetcher::cancel(const std::string& id) {
    std::lock_guard<std::mutex> lk(qMu_);
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
        [&id](const DownloadJob& job){ return job.id == id; }), queue_.end());
}

void Fetcher::retry(const std::string& id) {
    std::lock_guard<std::mutex> lk(qMu_);
    for (auto& job : queue_) {
        if (job.id == id && job.state == InstallState::Error) {
            job.state = InstallState::Queued;
            job.bytesDown = 0;
            job.errorMsg.clear();
        }
    }
}

std::vector<DownloadJob> Fetcher::queueSnapshot() {
    std::lock_guard<std::mutex> lk(qMu_);
    return queue_;
}

bool Fetcher::isDownloading() const {
    std::lock_guard<std::mutex> lk(qMu_);
    for (const auto& job : queue_)
        if (job.state == InstallState::Downloading) return true;
    return false;
}

int Fetcher::activeCount() const {
    std::lock_guard<std::mutex> lk(qMu_);
    int count = 0;
    for (const auto& job : queue_)
        if (job.state == InstallState::Downloading || job.state == InstallState::Queued)
            ++count;
    return count;
}
