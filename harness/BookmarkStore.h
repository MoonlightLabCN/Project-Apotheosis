#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Harness {

// WinRT-free local bookmark domain. Cloud adapters must consume the same stable
// IDs/revisions/tombstones; this node performs no network operations.
struct Bookmark {
    std::string id;
    std::string url;
    std::string title;
    std::int64_t revision { 0 };
    std::int64_t updatedAt { 0 };
    bool deleted { false };
};

class BookmarkStore {
public:
    static constexpr int kSchemaVersion = 2;
    static constexpr size_t kMaxFileBytes = 2 * 1024 * 1024;
    static constexpr size_t kMaxEntries = 2000;
    static constexpr size_t kMaxUrlBytes = 4096;
    static constexpr size_t kMaxTitleBytes = 1024;
    static constexpr size_t kMaxAccountBytes = 128;

    // Injected for host tests; the default uses ordinary files and atomic rename.
    struct FileSystem {
        virtual ~FileSystem() {}
        // 1 = read, 0 = absent, -1 = unreadable/oversized (never migrate over it).
        virtual int readFile(const std::string& path, std::string& out) = 0;
        virtual bool writeFile(const std::string& path, const std::string& bytes) = 0;
        virtual bool replaceFile(const std::string& tempPath, const std::string& finalPath) = 0;
        virtual bool removeFile(const std::string& path) = 0;
    };

    enum class LoadStatus { Loaded, Created, Invalid };

    explicit BookmarkStore(FileSystem* fileSystem = nullptr);
    ~BookmarkStore();
    BookmarkStore(const BookmarkStore&) = delete;
    BookmarkStore& operator=(const BookmarkStore&) = delete;

    // Loads v2 if present (legacy is then ignored forever). Otherwise imports
    // bookmarks.tsv once and immediately persists v2. Invalid v2 is never
    // overwritten implicitly; the caller must keep the previous UI state.
    LoadStatus load(const std::string& finalPath, const std::string& legacyPath,
                    const std::string& accountKey, std::int64_t now);
    bool save();
    bool loaded() const { return m_loaded; }

    const std::vector<Bookmark>& entries() const { return m_entries; }
    std::vector<Bookmark> activeBookmarks() const;

    bool upsert(const std::string& url, const std::string& title, std::int64_t now);
    bool remove(const std::string& url, std::int64_t now);
    bool clear(std::int64_t now);
private:
    FileSystem* m_fileSystem { nullptr };
    std::string m_finalPath;
    std::string m_accountKey { "local" };
    std::vector<Bookmark> m_entries;
    std::uint64_t m_nextId { 1 };
    bool m_loaded { false };
    bool m_ownsFileSystem { false };

    std::string allocateId();
    bool parseDocument(const std::string& bytes);
    std::string serialize() const;
    bool importLegacy(const std::string& bytes, std::int64_t now);
};

} // namespace Harness
