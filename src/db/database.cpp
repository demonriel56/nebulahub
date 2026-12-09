// NEBULA HUB — Database implementation
// Uses a minimal hand-rolled JSON parser (no deps beyond libc)
// for PS4 compatibility — no Boost, no nlohmann on this platform.

#include "database.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <ctime>
#include <sys/stat.h>
#include <orbis/libkernel.h>

// ─────────────────────────────────────────────
//  Minimal JSON value extraction helpers
// ─────────────────────────────────────────────

static size_t jsonValueStart(const std::string& src, const std::string& key) {
    const std::string quoted = "\"" + key + "\"";
    size_t pos = src.find(quoted);
    if (pos == std::string::npos) return std::string::npos;
    pos = src.find(':', pos + quoted.size());
    if (pos == std::string::npos) return std::string::npos;
    ++pos;
    while (pos < src.size() && std::isspace((unsigned char)src[pos])) ++pos;
    return pos;
}

static bool readJsonQuoted(const std::string& src, size_t& pos, std::string& out) {
    if (pos >= src.size() || src[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < src.size()) {
        char ch = src[pos++];
        if (ch == '"') return true;
        if (ch == '\\') {
            if (pos >= src.size()) return false;
            char esc = src[pos++];
            switch (esc) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                default: out += esc; break;
            }
        } else {
            out += ch;
        }
    }
    return false;
}

static std::string jsonString(const std::string& src, const std::string& key) {
    size_t pos = jsonValueStart(src, key);
    std::string value;
    if (pos == std::string::npos || !readJsonQuoted(src, pos, value)) return "";
    return value;
}

static uint64_t jsonUint(const std::string& src, const std::string& key) {
    size_t pos = jsonValueStart(src, key);
    if (pos == std::string::npos) return 0;
    uint64_t v = 0;
    while (pos < src.size() && std::isdigit((unsigned char)src[pos]))
        v = v * 10 + (src[pos++] - '0');
    return v;
}

static bool jsonBool(const std::string& src, const std::string& key) {
    size_t pos = jsonValueStart(src, key);
    if (pos == std::string::npos) return false;
    return src.compare(pos, 4, "true") == 0;
}

static std::vector<std::string> jsonStringArray(const std::string& src, const std::string& key) {
    std::vector<std::string> out;
    size_t pos = jsonValueStart(src, key);
    if (pos == std::string::npos || pos >= src.size() || src[pos] != '[') return out;
    ++pos;
    while (pos < src.size()) {
        while (pos < src.size() && std::isspace((unsigned char)src[pos])) ++pos;
        if (pos >= src.size() || src[pos] == ']') break;
        std::string value;
        if (!readJsonQuoted(src, pos, value)) break;
        out.push_back(value);
        while (pos < src.size() && std::isspace((unsigned char)src[pos])) ++pos;
        if (pos < src.size() && src[pos] == ',') ++pos;
        else if (pos < src.size() && src[pos] == ']') break;
        else break;
    }
    return out;
}

// Split a JSON array of objects by their opening brace
static std::vector<std::string> splitObjects(const std::string& src) {
    std::vector<std::string> objs;
    int depth = 0;
    size_t start = std::string::npos;
    bool inString = false, escaped = false;
    for (size_t i = 0; i < src.size(); ++i) {
        char ch = src[i];
        if (inString) {
            if (escaped) escaped = false;
            else if (ch == '\\') escaped = true;
            else if (ch == '"') inString = false;
            continue;
        }
        if (ch == '"') inString = true;
        else if (ch == '{') {
            if (depth == 0) start = i;
            ++depth;
        } else if (ch == '}' && depth > 0) {
            --depth;
            if (depth == 0 && start != std::string::npos)
                objs.push_back(src.substr(start, i - start + 1));
        }
    }
    return objs;
}

// ─────────────────────────────────────────────
//  Database impl
// ─────────────────────────────────────────────

Database::Database() {}

void Database::load(const std::string& path) {
    dbPath_ = path;
    std::ifstream f(path);
    if (!f) {
        // First launch: seed the writable database from the manifest bundled
        // inside the PKG so the library can be browsed without internet.
        mkdir(DATA_DIR, 0755);
        std::ifstream seed("/app0/manifest/manifest.json");
        if (!seed) {
            seed.clear();
            seed.open("app0:/manifest/manifest.json");
        }
        if (!seed) return;
        std::ostringstream seedText;
        seedText << seed.rdbuf();
        parseJson(seedText.str());
        manifestTimestamp_ = (uint64_t)time(nullptr);
        save(path);
        return;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    parseJson(ss.str());
}

void Database::save(const std::string& path) {
    std::ofstream f(path);
    if (f) f << serializeJson();
}

void Database::importManifest(const std::string& jsonText) {
    // Merge new entries, preserve local install state + favorites
    std::unordered_map<std::string, ContentEntry> existing = entries_;
    parseJson(jsonText);
    for (auto& [id, e] : entries_) {
        if (existing.count(id)) {
            e.installState  = existing[id].installState;
            e.favorite      = existing[id].favorite;
            e.localPath     = existing[id].localPath;
            e.previewPath   = existing[id].previewPath;
        }
    }
    manifestTimestamp_ = (uint64_t)time(nullptr);
    save(dbPath_);
}

bool Database::isStale() const {
    if (manifestTimestamp_ == 0) return true;
    uint64_t now = (uint64_t)time(nullptr);
    return (now - manifestTimestamp_) > 86400; // 24 h
}

void Database::parseJson(const std::string& json) {
    // Accept compact or pretty-printed JSON (whitespace after colons).
    size_t pos = jsonValueStart(json, "entries");
    if (pos == std::string::npos || pos >= json.size() || json[pos] != '[') return;
    ++pos;
    auto end = json.rfind(']');
    if (end == std::string::npos || end < pos) return;
    std::string arr = json.substr(pos, end - pos);
    uint64_t savedTimestamp = jsonUint(json, "timestamp");
    if (savedTimestamp) manifestTimestamp_ = savedTimestamp;
    auto objs = splitObjects(arr);
    for (auto& obj : objs) {
        ContentEntry e;
        e.id            = jsonString(obj, "id");
        if (e.id.empty()) continue;
        e.name          = jsonString(obj, "name");
        std::string t   = jsonString(obj, "type");
        e.type          = (t == "theme") ? ContentType::Theme : ContentType::Avatar;
        e.category      = jsonString(obj, "category");
        e.subcategory   = jsonString(obj, "subcategory");
        e.animated      = jsonBool(obj, "animated");
        e.previewUrl    = jsonString(obj, "preview_url");
        e.downloadUrl   = jsonString(obj, "download_url");
        e.pkgStubUrl    = jsonString(obj, "pkg_stub_url");
        e.pkgPayloadUrl = jsonString(obj, "pkg_payload_url");
        e.fileSize      = jsonUint(obj, "file_size");
        e.stubSize      = jsonUint(obj, "stub_size");
        e.payloadSize   = jsonUint(obj, "payload_size");
        e.fileFormat    = jsonString(obj, "file_format");
        e.source        = jsonString(obj, "source");
        e.installMethod = jsonString(obj, "install_method");
        uint64_t state = jsonUint(obj, "install_state");
        if (state <= (uint64_t)InstallState::Error)
            e.installState = (InstallState)state;
        e.favorite      = jsonBool(obj, "favorite");
        e.localPath     = jsonString(obj, "local_path");
        e.tags          = jsonStringArray(obj, "tags");
        entries_[e.id]  = e;
    }
}

static std::string jsonEscape(const std::string& value) {
    std::string out;
    out.reserve(value.size() + 8);
    for (unsigned char ch : value) {
        switch (ch) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                // JSON forbids unescaped control bytes. Preserve printable UTF-8
                // bytes and replace other control bytes with a plain space.
                out += (ch < 0x20) ? ' ' : (char)ch;
                break;
        }
    }
    return out;
}

std::string Database::serializeJson() const {
    // Write compact, valid JSON for persistence. Every string field must be
    // escaped because remote names/URLs and local paths are not trusted input.
    std::ostringstream o;
    o << "{\"timestamp\":" << manifestTimestamp_ << ",\"entries\":[\n";
    bool first = true;
    for (const auto& pair : entries_) {
        const ContentEntry& e = pair.second;
        if (!first) o << ",\n";
        first = false;
        o << "{\"id\":\"" << jsonEscape(e.id) << "\","
          << "\"name\":\"" << jsonEscape(e.name) << "\","
          << "\"type\":\"" << (e.type == ContentType::Theme ? "theme" : "avatar") << "\","
          << "\"category\":\"" << jsonEscape(e.category) << "\","
          << "\"subcategory\":\"" << jsonEscape(e.subcategory) << "\","
          << "\"animated\":" << (e.animated ? "true" : "false") << ","
          << "\"preview_url\":\"" << jsonEscape(e.previewUrl) << "\","
          << "\"download_url\":\"" << jsonEscape(e.downloadUrl) << "\","
          << "\"pkg_stub_url\":\"" << jsonEscape(e.pkgStubUrl) << "\","
          << "\"pkg_payload_url\":\"" << jsonEscape(e.pkgPayloadUrl) << "\","
          << "\"file_size\":" << e.fileSize << ","
          << "\"stub_size\":" << e.stubSize << ","
          << "\"payload_size\":" << e.payloadSize << ","
          << "\"file_format\":\"" << jsonEscape(e.fileFormat) << "\","
          << "\"source\":\"" << jsonEscape(e.source) << "\","
          << "\"install_method\":\"" << jsonEscape(e.installMethod) << "\","
          << "\"install_state\":" << (int)e.installState << ","
          << "\"favorite\":" << (e.favorite ? "true" : "false") << ","
          << "\"local_path\":\"" << jsonEscape(e.localPath) << "\","
          << "\"tags\":[";
        for (size_t i = 0; i < e.tags.size(); ++i) {
            if (i) o << ",";
            o << "\"" << jsonEscape(e.tags[i]) << "\"";
        }
        o << "]}";
    }
    o << "\n]}";
    return o.str();
}

// ─── Helpers ───

std::string Database::lower(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = (char)std::tolower((unsigned char)c);
    return out;
}

bool Database::contains(const std::string& haystack, const std::string& needle) {
    return lower(haystack).find(lower(needle)) != std::string::npos;
}

// ─── Queries ───

std::vector<ContentEntry*> Database::all() {
    std::vector<ContentEntry*> out;
    for (auto& [id, e] : entries_) out.push_back(&e);
    return out;
}

std::vector<ContentEntry*> Database::byType(ContentType t) {
    std::vector<ContentEntry*> out;
    for (auto& [id, e] : entries_)
        if (e.type == t) out.push_back(&e);
    return out;
}

std::vector<ContentEntry*> Database::byCategory(ContentType t, const std::string& cat) {
    std::vector<ContentEntry*> out;
    for (auto& [id, e] : entries_)
        if (e.type == t && lower(e.category) == lower(cat)) out.push_back(&e);
    return out;
}

std::vector<ContentEntry*> Database::favorites() {
    std::vector<ContentEntry*> out;
    for (auto& [id, e] : entries_)
        if (e.favorite) out.push_back(&e);
    return out;
}

std::vector<ContentEntry*> Database::installed() {
    std::vector<ContentEntry*> out;
    for (auto& [id, e] : entries_)
        if (e.installState == InstallState::Done) out.push_back(&e);
    return out;
}

std::vector<ContentEntry*> Database::search(const std::string& query,
                                              ContentType filter,
                                              bool animatedOnly) {
    std::vector<ContentEntry*> out;
    for (auto& [id, e] : entries_) {
        if (filter != (ContentType)255 && e.type != filter) continue;
        if (animatedOnly && !e.animated) continue;
        bool match = contains(e.name, query)
                  || contains(e.category, query)
                  || contains(e.subcategory, query);
        if (!match) {
            for (auto& tag : e.tags)
                if (contains(tag, query)) { match = true; break; }
        }
        if (match) out.push_back(&e);
    }
    // Sort by name
    std::sort(out.begin(), out.end(), [](ContentEntry* a, ContentEntry* b){
        return a->name < b->name;
    });
    return out;
}

ContentEntry* Database::byId(const std::string& id) {
    auto it = entries_.find(id);
    return it != entries_.end() ? &it->second : nullptr;
}

void Database::toggleFavorite(const std::string& id) {
    auto* e = byId(id);
    if (e) e->favorite = !e->favorite;
}

void Database::setInstallState(const std::string& id, InstallState s,
                                const std::string& localPath) {
    auto* e = byId(id);
    if (!e) return;
    e->installState = s;
    if (!localPath.empty()) e->localPath = localPath;
}

size_t Database::totalAvatars() const {
    size_t n = 0;
    for (auto& [id, e] : entries_) if (e.type == ContentType::Avatar) ++n;
    return n;
}

size_t Database::totalThemes() const {
    size_t n = 0;
    for (auto& [id, e] : entries_) if (e.type == ContentType::Theme) ++n;
    return n;
}

std::vector<std::string> Database::avatarCategories() {
    std::vector<std::string> cats;
    for (auto& [id, e] : entries_) {
        if (e.type != ContentType::Avatar) continue;
        if (std::find(cats.begin(), cats.end(), e.category) == cats.end())
            cats.push_back(e.category);
    }
    std::sort(cats.begin(), cats.end());
    return cats;
}

std::vector<std::string> Database::themeCategories() {
    std::vector<std::string> cats;
    for (auto& [id, e] : entries_) {
        if (e.type != ContentType::Theme) continue;
        if (std::find(cats.begin(), cats.end(), e.category) == cats.end())
            cats.push_back(e.category);
    }
    std::sort(cats.begin(), cats.end());
    return cats;
}
