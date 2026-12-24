#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Harness {

// Local, timestamped browsing history. Newest record is first. Revisiting a URL
// moves its existing record to the front rather than creating a duplicate.
// This domain has no network, account, or private-browsing integration.
struct HistoryRecord {
    std::string id;
    std::string url;
    std::string title;
    std::int64_t visitedAt { 0 };
};

class HistoryStore {
public:
    static constexpr int kSchemaVersion = 1;
    static constexpr size_t kMaxEntries = 300;
    static constexpr size_t kMaxFileBytes = 1024 * 1024;
    static constexpr size_t kMaxUrlBytes = 4096;
    static constexpr size_t kMaxTitleBytes = 1024;

    // Same injectable filesystem contract as BookmarkStore.
    struct FileSystem {
        virtual ~FileSystem() {}
        virtual int readFile(const std::string& path, std::string& out) = 0; // 1/0/-1
        virtual bool writeFile(const std::string& path, const std::string& bytes) = 0;
        virtual bool replaceFile(const std::string& tempPath, const std::string& finalPath) = 0;
        virtual bool removeFile(const std::string& path) = 0;
    };

    enum class LoadStatus { Loaded, Created, Invalid };

    explicit HistoryStore(FileSystem* fileSystem = nullptr);
    ~HistoryStore();
    HistoryStore(const HistoryStore&) = delete;
    HistoryStore& operator=(const HistoryStore&) = delete;

    // Existing history.json wins forever; otherwise history.tsv is imported
    // once. Invalid v1 data is preserved and never replaced by legacy content.
    LoadStatus load(const std::string& finalPath, const std::string& legacyPath, std::int64_t now);
    bool save();
    bool loaded() const { return m_loaded; }
    const std::vector<HistoryRecord>& records() const { return m_records; }

    bool add(const std::string& url, const std::string& title, std::int64_t visitedAt);
    bool remove(const std::string& id);
    bool clear();

private:
    FileSystem* m_fileSystem { nullptr };
    bool m_ownsFileSystem { false };
    bool m_loaded { false };
    std::string m_finalPath;
    std::vector<HistoryRecord> m_records;
    std::uint64_t m_nextId { 1 };

    std::string allocateId();
    bool importLegacy(const std::string& bytes, std::int64_t now);
    std::string serialize() const;
};

} // namespace Harness
