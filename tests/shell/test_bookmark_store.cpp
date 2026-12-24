#include "BookmarkStore.h"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include <vector>

using Harness::BookmarkStore;

struct FakeFileSystem : BookmarkStore::FileSystem {
    std::map<std::string, std::string> files;
    bool failWrite = false;
    bool failReplace = false;
    int reads = 0;

    int readFile(const std::string& path, std::string& out) override {
        ++reads;
        auto it = files.find(path);
        if (it == files.end()) return 0;
        out = it->second;
        return 1;
    }
    bool writeFile(const std::string& path, const std::string& bytes) override {
        if (failWrite) return false;
        files[path] = bytes;
        return true;
    }
    bool replaceFile(const std::string& tempPath, const std::string& finalPath) override {
        if (failReplace) return false;
        auto it = files.find(tempPath);
        if (it == files.end()) return false;
        files[finalPath] = it->second;
        files.erase(it);
        return true;
    }
    bool removeFile(const std::string& path) override {
        return files.erase(path) != 0;
    }
};

static std::string entry(const BookmarkStore& store, size_t index) {
    const auto entries = store.activeBookmarks();
    assert(index < entries.size());
    return entries[index].id;
}

int main() {
    const std::string finalPath = "state/bookmarks.json";
    const std::string legacyPath = "state/bookmarks.tsv";
    const std::string tempPath = finalPath + ".tmp";

    // Legacy import preserves row order/data and is idempotent; subsequent
    // edits never read the legacy file again.
    {
        FakeFileSystem fs;
        fs.files[legacyPath] = "https://a.example/\tAlpha\thidden\nhttps://b.example/\tBeta\nhttps://a.example/\tDuplicate\n\n";
        BookmarkStore store(&fs);
        assert(store.load(finalPath, legacyPath, "local", 100) == BookmarkStore::LoadStatus::Created);
        auto active = store.activeBookmarks();
        assert(active.size() == 3);
        assert(active[0].url == "https://a.example/" && active[0].title == "Alpha");
        assert(active[1].url == "https://b.example/" && active[1].title == "Beta");
        assert(active[2].title == "Duplicate");
        assert(active[0].revision == 1 && active[0].updatedAt == 100);
        const std::string firstId = active[0].id;
        assert(firstId != active[2].id);
        assert(fs.files.count(finalPath) == 1 && fs.files.count(tempPath) == 0);

        fs.files[legacyPath] = "https://evil.example/\tMust not return\n";
        const int reads = fs.reads;
        BookmarkStore reopened(&fs);
        assert(reopened.load(finalPath, legacyPath, "local", 200) == BookmarkStore::LoadStatus::Loaded);
        assert(fs.reads == reads + 1); // v2 only, no legacy fallback
        assert(reopened.activeBookmarks().size() == 3);
        assert(entry(reopened, 0) == firstId);
        assert(reopened.save());
    }

    // Toggle updates only the first URL match; removal tombstones all legacy
    // duplicates. IDs/revisions remain stable across reload.
    {
        FakeFileSystem fs;
        fs.files[legacyPath] = "https://a.example/\tAlpha\nhttps://a.example/\tSecond\n";
        BookmarkStore store(&fs);
        assert(store.load(finalPath, legacyPath, "local", 1) == BookmarkStore::LoadStatus::Created);
        const std::string firstId = entry(store, 0);
        const std::string secondId = entry(store, 1);
        assert(store.upsert("https://a.example/", "Renamed", 2));
        assert(store.activeBookmarks()[0].title == "Renamed");
        assert(store.activeBookmarks()[0].revision == 2);
        assert(store.activeBookmarks()[0].id == firstId);
        assert(store.remove("https://a.example/", 3));
        assert(store.activeBookmarks().empty());
        assert(store.save());
        BookmarkStore reopened(&fs);
        assert(reopened.load(finalPath, legacyPath, "local", 4) == BookmarkStore::LoadStatus::Loaded);
        assert(reopened.entries().size() == 2);
        assert(reopened.entries()[0].deleted && reopened.entries()[0].id == firstId);
        assert(reopened.entries()[1].deleted && reopened.entries()[1].id == secondId);
        assert(reopened.entries()[0].revision == 3 && reopened.entries()[0].updatedAt == 3);
        assert(reopened.remove("https://a.example/", 5) == false);
    }

    // Unicode, escaped control characters and surrogate-pair JSON round trip.
    {
        FakeFileSystem fs;
        BookmarkStore store(&fs);
        assert(store.load(finalPath, legacyPath, "local", 1) == BookmarkStore::LoadStatus::Created);
        const std::string url = "https://example.test/搜索?q=😀";
        const std::string title = "标题\tline\nquote\"slash\\ 😀";
        assert(store.upsert(url, title, 2));
        assert(store.save());
        BookmarkStore reopened(&fs);
        assert(reopened.load(finalPath, legacyPath, "local", 3) == BookmarkStore::LoadStatus::Loaded);
        assert(reopened.activeBookmarks()[0].url == url);
        assert(reopened.activeBookmarks()[0].title == title);
        assert(reopened.activeBookmarks()[0].id == entry(store, 0));
    }

    // Bounds reject oversized input without replacing the prior document;
    // valid UTF-8 at the title boundary is never split.
    {
        FakeFileSystem fs;
        BookmarkStore store(&fs);
        assert(store.load(finalPath, legacyPath, "local", 1) == BookmarkStore::LoadStatus::Created);
        assert(store.upsert("https://ok.example/", "ok", 2));
        assert(store.save());
        const std::string old = fs.files[finalPath];
        assert(!store.upsert(std::string(BookmarkStore::kMaxUrlBytes + 1, 'x'), "x", 3));
        assert(!store.upsert("https://x.example/", std::string(BookmarkStore::kMaxTitleBytes + 1, 'x'), 3));
        assert(!store.upsert("", "x", 3));
        assert(store.save() && fs.files[finalPath] == old);
        assert(!store.upsert("https://invalid.example/\xff", "x", 3)); // invalid UTF-8 rejected below by serializer/parser
    }

    // Corrupt/truncated/unknown-schema v2 is rejected, preserved and never
    // replaced by legacy data or an empty store.
    {
        for (const std::string& corrupt : std::vector<std::string>{
                "", "{\"schema\":2", "{\"schema\":99,\"account\":\"local\",\"nextId\":1,\"bookmarks\":[]}",
                "{\"schema\":2,\"account\":\"other\",\"nextId\":1,\"bookmarks\":[]}",
                "{\"schema\":2,\"account\":\"local\",\"nextId\":1,\"bookmarks\":[{\"id\":\"x\"}]}"}) {
            FakeFileSystem fs;
            fs.files[finalPath] = corrupt;
            fs.files[legacyPath] = "https://legacy.example/\tLegacy\n";
            BookmarkStore store(&fs);
            assert(store.load(finalPath, legacyPath, "local", 1) == BookmarkStore::LoadStatus::Invalid);
            assert(!store.loaded());
            assert(fs.files[finalPath] == corrupt);
            assert(!store.save());
        }
    }

    // Oversized v2 and duplicate stable IDs are invalid rather than being // silently truncated or merged.
    {
        FakeFileSystem fs;
        fs.files[finalPath] = std::string(BookmarkStore::kMaxFileBytes + 1, 'x');
        BookmarkStore oversized(&fs);
        assert(oversized.load(finalPath, legacyPath, "local", 1) == BookmarkStore::LoadStatus::Invalid);
        assert(!oversized.save());
        fs.files[finalPath] = "{\"schema\":2,\"account\":\"local\",\"nextId\":1,\"bookmarks\":["
            "{\"id\":\"local-1\",\"url\":\"https://a.example/\",\"title\":\"A\",\"revision\":1,\"updatedAt\":1,\"deleted\":0},"
            "{\"id\":\"local-1\",\"url\":\"https://b.example/\",\"title\":\"B\",\"revision\":1,\"updatedAt\":1,\"deleted\":0}]}";
        BookmarkStore duplicate(&fs);
        assert(duplicate.load(finalPath, legacyPath, "local", 1) == BookmarkStore::LoadStatus::Invalid);
    }

    // A failed first migration leaves legacy bytes untouched and retries on
    // the next launch instead of claiming a successful migration.
    {
        FakeFileSystem fs;
        const std::string legacy = "https://legacy.example/\tLegacy\n";
        fs.files[legacyPath] = legacy;
        fs.failWrite = true;
        BookmarkStore store(&fs);
        assert(store.load(finalPath, legacyPath, "local", 1) == BookmarkStore::LoadStatus::Invalid);
        assert(fs.files[legacyPath] == legacy && fs.files.count(finalPath) == 0);
        fs.failWrite = false;
        BookmarkStore retry(&fs);
        assert(retry.load(finalPath, legacyPath, "local", 2) == BookmarkStore::LoadStatus::Created);
        assert(retry.activeBookmarks().size() == 1);
    }

    // Injected temp-write/replace failures preserve the old file byte-for-byte
    // and clean up a written temp file after replacement failure.
    {
        FakeFileSystem fs;
        BookmarkStore store(&fs);
        assert(store.load(finalPath, legacyPath, "local", 1) == BookmarkStore::LoadStatus::Created);
        assert(store.upsert("https://old.example/", "Old", 2));
        assert(store.save());
        const std::string old = fs.files[finalPath];
        assert(store.upsert("https://new.example/", "New", 3));
        fs.failWrite = true;
        assert(!store.save() && fs.files[finalPath] == old && fs.files.count(tempPath) == 0);
        fs.failWrite = false;
        fs.failReplace = true;
        assert(!store.save() && fs.files[finalPath] == old && fs.files.count(tempPath) == 0);
        fs.failReplace = false;
        assert(store.save() && fs.files[finalPath] != old);
    }

    // Clear persists tombstones; new IDs never reuse tombstoned IDs.
    {
        FakeFileSystem fs;
        BookmarkStore store(&fs);
        assert(store.load(finalPath, legacyPath, "local", 1) == BookmarkStore::LoadStatus::Created);
        assert(store.upsert("https://one.example/", "One", 2));
        const std::string oldId = entry(store, 0);
        assert(store.clear(3));
        assert(store.save());
        assert(store.upsert("https://two.example/", "Two", 4));
        assert(store.save());
        assert(entry(store, 0) != oldId);
        BookmarkStore reopened(&fs);
        assert(reopened.load(finalPath, legacyPath, "local", 5) == BookmarkStore::LoadStatus::Loaded);
        assert(reopened.entries().size() == 2);
        assert(reopened.entries()[1].deleted && reopened.entries()[1].id == oldId);
        assert(reopened.activeBookmarks().size() == 1);
    }

    std::cout << "bookmark store tests passed\n";
}
