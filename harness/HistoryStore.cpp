#include "HistoryStore.h"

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

bool validUtf8(const std::string& text)
{
    size_t at = 0;
    unsigned cp = 0;
    while (at < text.size()) if (!nextUtf8(text, at, cp)) return false;
    return true;
}

std::string clampUtf8(const std::string& text, size_t limit)
{
    std::string out;
    size_t at = 0;
    unsigned cp = 0;
    while (at < text.size() && out.size() < limit) {
        const size_t start = at;
        if (!nextUtf8(text, at, cp) || out.size() + (at - start) > limit) break;
        out.append(text, start, at - start);
    }
    return out;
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
    bool parse(std::uint64_t& nextId, std::vector<HistoryRecord>& records)
    {
        if (!value(0)) return false;
        if (!m_nextId || m_records.size() > HistoryStore::kMaxEntries) return false;
        nextId = m_nextId;
        records = m_records;
        return true;
    }
private:
    struct Pair {
        std::string key, value;
        bool stringValue { false }, arrayValue { false };
        std::int64_t number { 0 };
    };
    const std::string& m_text;
    size_t m_at { 0 };
    int m_depth { 0 };
    bool m_schema { false }, m_hasRecords { false };
    std::uint64_t m_nextId { 0 };
    std::vector<HistoryRecord> m_records;

    void space() { while (m_at < m_text.size() && (m_text[m_at] == ' ' || m_text[m_at] == '\n' || m_text[m_at] == '\r' || m_text[m_at] == '\t')) ++m_at; }
    bool take(char c) { space(); if (m_at < m_text.size() && m_text[m_at] == c) { ++m_at; return true; } return false; }
    bool string(std::string& out)
    {
        space();
        if (m_at >= m_text.size() || m_text[m_at++] != '"') return false;
        out.clear();
        while (m_at < m_text.size()) {
            const unsigned char c = static_cast<unsigned char>(m_text[m_at++]);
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
        if (m_at < m_text.size() && m_text[m_at] == '[') { pair.arrayValue = true; ++m_at; return true; }
        if (m_at < m_text.size() && m_text[m_at] == '"') { pair.stringValue = true; return string(pair.value); }
        return integer(pair.number);
    }
    bool record(HistoryRecord& entry)
    {
        if (!take('{') || take('}')) return false;
        bool id = false, url = false, title = false, visited = false;
        do {
            Pair p;
            if (!keyValue(p)) return false;
            if (p.key == "id" && p.stringValue && !id) { entry.id = p.value; id = true; }
            else if (p.key == "url" && p.stringValue && !url) { entry.url = p.value; url = true; }
            else if (p.key == "title" && p.stringValue && !title) { entry.title = p.value; title = true; }
            else if (p.key == "visitedAt" && !p.stringValue && !visited) { entry.visitedAt = p.number; visited = true; }
            else return false;
        } while (take(','));
        return take('}') && id && url && title && visited && !entry.id.empty() && entry.id.size() <= 64 &&
            !entry.url.empty() && entry.url.size() <= HistoryStore::kMaxUrlBytes &&
            entry.title.size() <= HistoryStore::kMaxTitleBytes && validUtf8(entry.id) &&
            validUtf8(entry.url) && validUtf8(entry.title);
    }
    bool array()
    {
        if (take(']')) return true;
        do {
            HistoryRecord entry;
            if (!record(entry)) return false;
            m_records.push_back(entry);
            if (m_records.size() > HistoryStore::kMaxEntries) return false;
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
                if (p.number != HistoryStore::kSchemaVersion) return false;
                m_schema = true;
            } else if (p.key == "nextId" && !p.stringValue && !m_nextId) m_nextId = static_cast<std::uint64_t>(p.number);
            else if (p.key == "records" && p.arrayValue && !m_hasRecords) {
                m_hasRecords = true;
                if (!array()) return false;
            } else return false;
        } while (take(','));
        return take('}') && m_schema;
    }
    bool value(int)
    {
        if (++m_depth > 16) return false;
        const bool ok = object();
        --m_depth;
        space();
        return ok && m_at == m_text.size();
    }
};

class DefaultFileSystem final : public HistoryStore::FileSystem {
public:
    int readFile(const std::string& path, std::string& out) override
    {
#if defined(_WIN32) || defined(_MSC_VER)
        std::ifstream input(utf8ToWide(path), std::ios::binary | std::ios::ate);
#else
        std::ifstream input(path, std::ios::binary | std::ios::ate);
#endif
        if (!input) return 0;
        const std::streamoff size = input.tellg();
        if (size <= 0 || size > static_cast<std::streamoff>(HistoryStore::kMaxFileBytes)) return -1;
        input.seekg(0);
        out.resize(static_cast<size_t>(size));
        input.read(&out[0], size);
        return input.good() || input.eof() ? 1 : -1;
    }
    bool writeFile(const std::string& path, const std::string& bytes) override
    {
#if defined(_WIN32) || defined(_MSC_VER)
        std::ofstream output(utf8ToWide(path), std::ios::binary | std::ios::trunc);
#else
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
#endif
        if (!output) return false;
        output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        output.flush();
        return output.good();
    }
    bool replaceFile(const std::string& tempPath, const std::string& finalPath) override
    {
#if defined(_WIN32) || defined(_MSC_VER)
        return MoveFileExW(utf8ToWide(tempPath).c_str(), utf8ToWide(finalPath).c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
        return std::rename(tempPath.c_str(), finalPath.c_str()) == 0;
#endif
    }
    bool removeFile(const std::string& path) override
    {
#if defined(_WIN32) || defined(_MSC_VER)
        return DeleteFileW(utf8ToWide(path).c_str()) != 0;
#else
        return std::remove(path.c_str()) == 0;
#endif
    }
};

} // namespace

HistoryStore::HistoryStore(FileSystem* fileSystem)
    : m_fileSystem(fileSystem ? fileSystem : new DefaultFileSystem())
{
    m_ownsFileSystem = !fileSystem;
}

HistoryStore::~HistoryStore()
{
    if (m_ownsFileSystem) delete m_fileSystem;
}

std::string HistoryStore::allocateId()
{
    return "history-" + std::to_string(m_nextId++);
}

HistoryStore::LoadStatus HistoryStore::load(const std::string& finalPath, const std::string& legacyPath, std::int64_t now)
{
    m_loaded = false;
    m_records.clear();
    m_nextId = 1;
    m_finalPath = finalPath;
    std::string bytes;
    const int finalRead = m_fileSystem->readFile(finalPath, bytes);
    if (finalRead < 0) return LoadStatus::Invalid;
    if (finalRead > 0) {
        std::uint64_t nextId = 1;
        std::vector<HistoryRecord> records;
        Parser parser(bytes);
        if (!parser.parse(nextId, records)) return LoadStatus::Invalid;
        for (size_t i = 0; i < records.size(); ++i) {
            for (size_t j = 0; j < i; ++j)
                if (records[i].id == records[j].id || records[i].url == records[j].url) return LoadStatus::Invalid;
        }
        std::uint64_t maxId = 0;
        for (const auto& record : records) {
            if (record.id.compare(0, 8, "history-") == 0) {
                const std::string suffix = record.id.substr(8);
                if (!suffix.empty() && suffix.find_first_not_of("0123456789") == std::string::npos) {
                    try {
                        const std::uint64_t n = std::stoull(suffix);
                        maxId = std::max(maxId, n);
                    } catch (...) { return LoadStatus::Invalid; }
                }
            }
        }
        if (maxId >= nextId) {
            if (maxId == std::numeric_limits<std::uint64_t>::max()) return LoadStatus::Invalid;
            nextId = maxId + 1;
        }
        m_records = std::move(records);
        m_nextId = nextId;
        m_loaded = true;
        return LoadStatus::Loaded;
    }
    const int legacyRead = m_fileSystem->readFile(legacyPath, bytes);
    if (legacyRead < 0) return LoadStatus::Invalid;
    if (legacyRead > 0) {
        if (!importLegacy(bytes, now)) {
            m_records.clear();
            return LoadStatus::Invalid;
        }
    }
    m_loaded = true;
    return save() ? LoadStatus::Created : LoadStatus::Invalid;
}

bool HistoryStore::importLegacy(const std::string& bytes, std::int64_t now)
{
    if (bytes.size() > 1024 * 1024) return false;
    std::istringstream input(bytes);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const size_t first = line.find('\t');
        const size_t second = first == std::string::npos ? std::string::npos : line.find('\t', first + 1);
        HistoryRecord record;
        record.url = clampUtf8(line.substr(0, first), kMaxUrlBytes);
        record.title = first == std::string::npos ? std::string() : clampUtf8(line.substr(first + 1,
            second == std::string::npos ? std::string::npos : second - first - 1), kMaxTitleBytes);
        const std::string extra = second == std::string::npos ? std::string() : line.substr(second + 1);
        record.visitedAt = now;
        if (!extra.empty() && extra.find_first_not_of("0123456789") == std::string::npos) {
            try {
                const std::uint64_t value = std::stoull(extra);
                if (value <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
                    record.visitedAt = static_cast<std::int64_t>(value);
            } catch (...) { return false; }
        }
        if (!validUtf8(record.url) || !validUtf8(record.title)) return false;
        if (!record.url.empty()) {
            auto existing = std::find_if(m_records.begin(), m_records.end(), [&](const HistoryRecord& prior) {
                return prior.url == record.url;
            });
            if (existing != m_records.end()) {
                // Legacy files were already newest-first. Preserve that order;
                // collapse only accidental duplicate rows in place.
                existing->title = record.title;
                existing->visitedAt = record.visitedAt;
            } else {
                record.id = allocateId();
                m_records.push_back(record);
            }
        }
        if (m_records.size() >= kMaxEntries) break;
    }
    return true;
}

std::string HistoryStore::serialize() const
{
    std::string out = "{\"schema\":1,\"nextId\":" + std::to_string(m_nextId) + ",\"records\":[";
    bool first = true;
    for (const auto& record : m_records) {
        if (!first) out.push_back(',');
        first = false;
        out += "{\"id\":" + quote(record.id) + ",\"url\":" + quote(record.url) +
            ",\"title\":" + quote(record.title) + ",\"visitedAt\":" + std::to_string(record.visitedAt) + "}";
    }
    out += "]}";
    return out;
}

bool HistoryStore::save()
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

bool HistoryStore::add(const std::string& url, const std::string& title, std::int64_t visitedAt)
{
    if (!m_loaded || url.empty() || url.size() > kMaxUrlBytes || title.size() > kMaxTitleBytes ||
        visitedAt < 0 || !validUtf8(url) || !validUtf8(title)) return false;
    for (auto it = m_records.begin(); it != m_records.end(); ++it) {
        if (it->url == url) {
            it->title = title;
            it->visitedAt = visitedAt;
            const HistoryRecord updated = *it;
            m_records.erase(it);
            m_records.insert(m_records.begin(), updated);
            return true;
        }
    }
    if (m_records.size() >= kMaxEntries) m_records.pop_back();
    HistoryRecord record;
    record.id = allocateId();
    record.url = url;
    record.title = title;
    record.visitedAt = visitedAt;
    m_records.insert(m_records.begin(), record);
    return true;
}

bool HistoryStore::remove(const std::string& id)
{
    if (!m_loaded || id.empty()) return false;
    const auto it = std::find_if(m_records.begin(), m_records.end(), [&](const HistoryRecord& record) { return record.id == id; });
    if (it == m_records.end()) return false;
    m_records.erase(it);
    return true;
}

bool HistoryStore::clear()
{
    if (!m_loaded) return false;
    const bool changed = !m_records.empty();
    m_records.clear();
    return changed;
}

} // namespace Harness
