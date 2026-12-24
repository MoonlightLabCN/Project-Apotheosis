#include "BookmarkStore.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <limits>
#include <sstream>
#include <utility>

#if defined(_WIN32) || defined(_MSC_VER)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cstdio>
#include <unistd.h>
#endif

namespace Harness {
namespace {

void appendUtf8(std::string& out, unsigned cp)
{
    if (cp <= 0x7f) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else if (cp <= 0xffff) {
        out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else {
        out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    }
}

// Decode one scalar without accepting overlong sequences, surrogates or > U+10FFFF.
bool nextUtf8(const std::string& text, size_t& at, unsigned& cp)
{
    if (at >= text.size()) return false;
    const unsigned char a = static_cast<unsigned char>(text[at++]);
    if (a < 0x80) { cp = a; return true; }
    int count;
    if (a >= 0xc2 && a <= 0xdf) { count = 1; cp = a & 0x1f; }
    else if (a >= 0xe0 && a <= 0xef) { count = 2; cp = a & 0x0f; }
    else if (a >= 0xf0 && a <= 0xf4) { count = 3; cp = a & 0x07; }
    else return false;
    if (at + static_cast<size_t>(count) > text.size()) return false;
    for (int i = 0; i < count; ++i) {
        const unsigned char b = static_cast<unsigned char>(text[at++]);
        if ((b & 0xc0) != 0x80) return false;
        cp = (cp << 6) | (b & 0x3f);
    }
    if ((count == 2 && cp < 0x800) || (count == 3 && cp < 0x10000) ||
        (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return false;
    return true;
}

std::string clampUtf8(const std::string& text, size_t limit)
{
    std::string out;
    out.reserve(std::min(limit, text.size()));
    size_t at = 0;
    unsigned cp = 0;
    while (at < text.size() && out.size() < limit) {
        const size_t start = at;
        if (!nextUtf8(text, at, cp)) break;
        if (out.size() + (at - start) > limit) break;
        out.append(text, start, at - start);
    }
    return out;
}

bool validUtf8(const std::string& text)
{
    size_t at = 0;
    unsigned cp = 0;
    while (at < text.size()) if (!nextUtf8(text, at, cp)) return false;
    return true;
}

#if defined(_WIN32) || defined(_MSC_VER)
std::wstring utf8ToWide(const std::string& text)
{
    std::wstring out;
    size_t at = 0;
    unsigned cp = 0;
    while (at < text.size()) {
        if (!nextUtf8(text, at, cp)) return std::wstring();
        if (cp <= 0xffff) out.push_back(static_cast<wchar_t>(cp));
        else {
            cp -= 0x10000;
            out.push_back(static_cast<wchar_t>(0xd800 | (cp >> 10)));
            out.push_back(static_cast<wchar_t>(0xdc00 | (cp & 0x3ff)));
        }
    }
    return out;
}
#endif

std::string quote(const std::string& text)
{
    static const char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (unsigned char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                out += "\\u00";
                out.push_back(hex[c >> 4]);
                out.push_back(hex[c & 15]);
            } else out.push_back(static_cast<char>(c));
        }
    }
    out.push_back('"');
    return out;
}

class Parser {
public:
    explicit Parser(const std::string& text) : m_text(text) {}
    bool parse(std::string& account, std::uint64_t& nextId, std::vector<Bookmark>& entries)
    {
        if (!value(0)) return false;
        if (m_account.empty() || m_account.size() > BookmarkStore::kMaxAccountBytes || !m_nextId || !validUtf8(m_account)) return false;
        if (m_entries.size() > BookmarkStore::kMaxEntries) return false;
        account = m_account;
        nextId = m_nextId;
        entries = m_entries;
        return true;
    }

private:
    struct Pair { std::string key; std::string value; bool stringValue { false }; bool arrayValue { false }; std::int64_t number { 0 }; };
    const std::string& m_text;
    size_t m_at { 0 };
    int m_depth { 0 };
    bool m_schema { false };
    bool m_hasBookmarks { false };
    std::string m_account;
    std::uint64_t m_nextId { 0 };
    std::vector<Bookmark> m_entries;

    void space() { while (m_at < m_text.size() && (m_text[m_at] == ' ' || m_text[m_at] == '\n' || m_text[m_at] == '\r' || m_text[m_at] == '\t')) ++m_at; }
    bool take(char c) { space(); if (m_at < m_text.size() && m_text[m_at] == c) { ++m_at; return true; } return false; }
    bool string(std::string& out)
    {
        space();
        if (m_at >= m_text.size() || m_text[m_at++] != '"') return false;
        out.clear();
        while (m_at < m_text.size()) {
            unsigned char c = static_cast<unsigned char>(m_text[m_at++]);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') { out.push_back(static_cast<char>(c)); continue; }
            if (m_at >= m_text.size()) return false;
            switch (m_text[m_at++]) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                unsigned cp = 0;
                if (!hex4(cp)) return false;
                if (cp >= 0xd800 && cp <= 0xdbff) {
                    if (m_at + 2 > m_text.size() || m_text[m_at++] != '\\' || m_text[m_at++] != 'u') return false;
                    unsigned low = 0;
                    if (!hex4(low) || low < 0xdc00 || low > 0xdfff) return false;
                    cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
                } else if (cp >= 0xdc00 && cp <= 0xdfff) return false;
                appendUtf8(out, cp);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool hex4(unsigned& out)
    {
        if (m_at + 4 > m_text.size()) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = m_text[m_at++];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= c - '0';
            else if (c >= 'a' && c <= 'f') out |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') out |= c - 'A' + 10;
            else return false;
        }
        return true;
    }
    bool integer(std::int64_t& out)
    {
        space();
        if (m_at >= m_text.size() || m_text[m_at] == '-') return false;
        std::uint64_t n = 0;
        const size_t start = m_at;
        while (m_at < m_text.size() && m_text[m_at] >= '0' && m_text[m_at] <= '9') {
            const unsigned d = static_cast<unsigned>(m_text[m_at++] - '0');
            if (n > (std::numeric_limits<std::uint64_t>::max() - d) / 10) return false;
            n = n * 10 + d;
        }
        if (m_at == start || n > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) return false;
        out = static_cast<std::int64_t>(n);
        return true;
    }
    bool keyValue(Pair& pair)
    {
        if (!string(pair.key) || !take(':')) return false;
        space();
        if (m_at < m_text.size() && m_text[m_at] == '[') {
            pair.arrayValue = true;
            ++m_at;
            return true;
        }
        if (m_at < m_text.size() && m_text[m_at] == '"') {
            pair.stringValue = true;
            return string(pair.value);
        }
        return integer(pair.number);
    }
    bool bookmark(Bookmark& entry)
    {
        if (!take('{')) return false;
        bool id = false, url = false, title = false, revision = false, updated = false, deleted = false;
        if (take('}')) return false;
        do {
            Pair p;
            if (!keyValue(p)) return false;
            if (p.key == "id" && p.stringValue && !id) { entry.id = p.value; id = true; }
            else if (p.key == "url" && p.stringValue && !url) { entry.url = p.value; url = true; }
            else if (p.key == "title" && p.stringValue && !title) { entry.title = p.value; title = true; }
            else if (p.key == "revision" && !p.stringValue && !revision) { entry.revision = p.number; revision = true; }
            else if (p.key == "updatedAt" && !p.stringValue && !updated) { entry.updatedAt = p.number; updated = true; }
            else if (p.key == "deleted" && !p.stringValue && !deleted) {
                if (p.number != 0 && p.number != 1) return false;
                entry.deleted = p.number == 1; deleted = true;
            } else return false;
        } while (take(','));
        return take('}') && id && url && title && revision && updated && deleted &&
            entry.id.size() <= 64 && !entry.url.empty() && entry.url.size() <= BookmarkStore::kMaxUrlBytes &&
            entry.title.size() <= BookmarkStore::kMaxTitleBytes && entry.revision > 0 &&
            validUtf8(entry.id) && validUtf8(entry.url) && validUtf8(entry.title);
    }
    bool array(std::vector<Bookmark>& entries)
    {
        if (take(']')) return true;
        do {
            Bookmark entry;
            if (!bookmark(entry)) return false;
            entries.push_back(entry);
            if (entries.size() > BookmarkStore::kMaxEntries) return false;
        } while (take(','));
        return take(']');
    }
    bool object()
    {
        if (!take('{') || take('}')) return false;
        do {
            Pair p;
            if (!keyValue(p)) return false;
            if (p.key == "schema" && !p.stringValue && !m_schema) {
                if (p.number != BookmarkStore::kSchemaVersion) return false;
                m_schema = true;
            } else if (p.key == "account" && p.stringValue && m_account.empty()) m_account = p.value;
            else if (p.key == "nextId" && !p.stringValue && !m_nextId) m_nextId = static_cast<std::uint64_t>(p.number);
            else if (p.key == "bookmarks" && p.arrayValue && !m_hasBookmarks) {
                m_hasBookmarks = true;
                if (!array(m_entries)) return false;
            } else return false;
        } while (take(','));
        return take('}') && m_schema;
    }
    bool value(int)
    {
        if (++m_depth > 16) return false;
        bool ok = object();
        --m_depth;
        space();
        return ok && m_at == m_text.size();
    }
};

class DefaultFileSystem final : public BookmarkStore::FileSystem {
public:
    int readFile(const std::string& path, std::string& out) override
    {
#if defined(_WIN32) || defined(_MSC_VER)
        const std::wstring widePath = utf8ToWide(path);
        if (widePath.empty()) return -1;
        HANDLE file = CreateFileW(widePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return GetLastError() == ERROR_FILE_NOT_FOUND ? 0 : -1;
        LARGE_INTEGER size;
        if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 ||
            size.QuadPart > static_cast<std::streamoff>(BookmarkStore::kMaxFileBytes)) {
            CloseHandle(file);
            return -1;
        }
        out.resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        const bool ok = ReadFile(file, &out[0], static_cast<DWORD>(out.size()), &read, nullptr) &&
            read == out.size();
        CloseHandle(file);
        return ok ? 1 : -1;
#else
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input) return 0;
        const std::streamoff size = input.tellg();
        if (size <= 0 || size > static_cast<std::streamoff>(BookmarkStore::kMaxFileBytes)) return -1;
        input.seekg(0);
        out.resize(static_cast<size_t>(size));
        input.read(&out[0], size);
        return input.good() || input.eof() ? 1 : -1;
#endif
    }
    bool writeFile(const std::string& path, const std::string& bytes) override
    {
#if defined(_WIN32) || defined(_MSC_VER)
        const std::wstring widePath = utf8ToWide(path);
        if (widePath.empty()) return false;
        HANDLE file = CreateFileW(widePath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
            written == bytes.size();
        CloseHandle(file);
        return ok;
#else
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        output.flush();
        return output.good();
#endif
    }
    bool replaceFile(const std::string& tempPath, const std::string& finalPath) override
    {
#ifdef _WIN32
        return MoveFileExW(utf8ToWide(tempPath).c_str(), utf8ToWide(finalPath).c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
        return std::rename(tempPath.c_str(), finalPath.c_str()) == 0;
#endif
    }
    bool removeFile(const std::string& path) override
    {
#ifdef _WIN32
        return DeleteFileW(utf8ToWide(path).c_str()) != 0;
#else
        return std::remove(path.c_str()) == 0;
#endif
    }
};

} // namespace

BookmarkStore::BookmarkStore(FileSystem* fileSystem)
    : m_fileSystem(fileSystem ? fileSystem : new DefaultFileSystem())
{
    m_ownsFileSystem = !fileSystem;
}

BookmarkStore::~BookmarkStore()
{
    if (m_ownsFileSystem) delete m_fileSystem;
}

std::string BookmarkStore::allocateId()
{
    return "local-" + std::to_string(m_nextId++);
}

std::vector<Bookmark> BookmarkStore::activeBookmarks() const
{
    std::vector<Bookmark> out;
    for (const auto& entry : m_entries) if (!entry.deleted) out.push_back(entry);
    return out;
}

BookmarkStore::LoadStatus BookmarkStore::load(const std::string& finalPath, const std::string& legacyPath,
                                              const std::string& accountKey, std::int64_t now)
{
    m_loaded = false;
    m_entries.clear();
    m_nextId = 1;
    m_finalPath = finalPath;
    m_accountKey = accountKey.empty() ? "local" : clampUtf8(accountKey, kMaxAccountBytes);
    std::string bytes;
    const int finalRead = m_fileSystem->readFile(finalPath, bytes);
    if (finalRead < 0) return LoadStatus::Invalid;
    if (finalRead > 0) {
        std::string storedAccount;
        std::vector<Bookmark> entries;
        Parser parser(bytes);
        if (!parser.parse(storedAccount, m_nextId, entries) || storedAccount != m_accountKey) return LoadStatus::Invalid;
        for (size_t i = 0; i < entries.size(); ++i) {
            for (size_t j = 0; j < i; ++j) if (entries[i].id == entries[j].id) return LoadStatus::Invalid;
        }
        std::uint64_t maxId = 0;
        for (const auto& entry : entries) {
            if (entry.id.compare(0, 6, "local-") == 0) {
                const std::string suffix = entry.id.substr(6);
                if (!suffix.empty() && suffix.find_first_not_of("0123456789") == std::string::npos) {
                    try {
                        const std::uint64_t n = std::stoull(suffix);
                        maxId = std::max(maxId, n);
                    } catch (...) { return LoadStatus::Invalid; }
                }
            }
        }
        if (maxId >= m_nextId) {
            if (maxId == std::numeric_limits<std::uint64_t>::max()) return LoadStatus::Invalid;
            m_nextId = maxId + 1;
        }
        m_entries = std::move(entries);
        m_loaded = true;
        return LoadStatus::Loaded;
    }
    const int legacyRead = m_fileSystem->readFile(legacyPath, bytes);
    if (legacyRead < 0) return LoadStatus::Invalid;
    if (legacyRead > 0) {
        if (!importLegacy(bytes, now)) return LoadStatus::Invalid;
        m_loaded = true;
        return save() ? LoadStatus::Created : LoadStatus::Invalid;
    }
    m_loaded = true;
    return save() ? LoadStatus::Created : LoadStatus::Invalid;
}

bool BookmarkStore::importLegacy(const std::string& bytes, std::int64_t now)
{
    if (bytes.size() > 1024 * 1024) return false;
    std::istringstream input(bytes);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const size_t first = line.find('\t');
        const size_t second = first == std::string::npos ? std::string::npos : line.find('\t', first + 1);
        Bookmark entry;
        entry.id = allocateId();
        entry.url = clampUtf8(line.substr(0, first), kMaxUrlBytes);
        entry.title = first == std::string::npos ? std::string() : clampUtf8(line.substr(first + 1,
            second == std::string::npos ? std::string::npos : second - first - 1), kMaxTitleBytes);
        entry.revision = 1;
        entry.updatedAt = now;
        if (!validUtf8(entry.url) || !validUtf8(entry.title)) return false;
        if (!entry.url.empty()) m_entries.push_back(entry);
        if (m_entries.size() >= kMaxEntries) break;
    }
    return true;
}

std::string BookmarkStore::serialize() const
{
    std::string out = "{\"schema\":2,\"account\":" + quote(m_accountKey) +
        ",\"nextId\":" + std::to_string(m_nextId) + ",\"bookmarks\":[";
    bool first = true;
    for (const auto& entry : m_entries) {
        if (!first) out.push_back(',');
        first = false;
        out += "{\"id\":" + quote(entry.id) + ",\"url\":" + quote(entry.url) +
            ",\"title\":" + quote(entry.title) + ",\"revision\":" + std::to_string(entry.revision) +
            ",\"updatedAt\":" + std::to_string(entry.updatedAt) + ",\"deleted\":" + (entry.deleted ? "1" : "0") + "}";
    }
    out += "]}";
    return out;
}

bool BookmarkStore::save()
{
    if (!m_loaded) return false;
    const std::string payload = serialize();
    if (payload.size() > kMaxFileBytes) return false;
    const std::string tempPath = m_finalPath + ".tmp";
    if (!m_fileSystem->writeFile(tempPath, payload)) return false;
    if (m_fileSystem->replaceFile(tempPath, m_finalPath)) return true;
    m_fileSystem->removeFile(tempPath);
    return false;
}

bool BookmarkStore::upsert(const std::string& url, const std::string& title, std::int64_t now)
{
    if (!m_loaded || url.empty() || url.size() > kMaxUrlBytes || title.size() > kMaxTitleBytes ||
        !validUtf8(url) || !validUtf8(title)) return false;
    for (auto& entry : m_entries) {
        if (!entry.deleted && entry.url == url) {
            if (entry.revision == std::numeric_limits<std::int64_t>::max()) return false;
            entry.title = title;
            ++entry.revision;
            entry.updatedAt = now;
            return true;
        }
    }
    if (m_entries.size() >= kMaxEntries) return false;
    Bookmark entry;
    entry.id = allocateId();
    entry.url = url;
    entry.title = title;
    entry.revision = 1;
    entry.updatedAt = now;
    m_entries.insert(m_entries.begin(), entry);
    return true;
}

bool BookmarkStore::remove(const std::string& url, std::int64_t now)
{
    if (!m_loaded || url.empty()) return false;
    bool changed = false;
    for (auto& entry : m_entries) {
        if (!entry.deleted && entry.url == url) {
            if (entry.revision == std::numeric_limits<std::int64_t>::max()) return false;
            entry.deleted = true;
            ++entry.revision;
            entry.updatedAt = now;
            changed = true;
        }
    }
    return changed;
}

bool BookmarkStore::clear(std::int64_t now)
{
    if (!m_loaded) return false;
    bool changed = false;
    for (auto& entry : m_entries) {
        if (!entry.deleted) {
            if (entry.revision == std::numeric_limits<std::int64_t>::max()) continue;
            entry.deleted = true;
            ++entry.revision;
            entry.updatedAt = now;
            changed = true;
        }
    }
    return changed;
}

} // namespace Harness
