#include "HistoryStore.h"

#include <cassert>
#include <iostream>
#include <map>
#include <string>
#include <vector>

using Harness::HistoryStore;

struct FakeFileSystem : HistoryStore::FileSystem {
    std::map<std::string, std::string> files;
    bool failWrite = false;
    bool failReplace = false;
    int readFile(const std::string& path, std::string& out) override {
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
    bool removeFile(const std::string& path) override { return files.erase(path) != 0; }
};

int main() {
    const std::string finalPath = "state/history.json";
    const std::string legacyPath = "state/history.tsv";
    const std::string tempPath = finalPath + ".tmp";

    // Same-URL revisit retains its ID and moves it to newest without duplicate.
    {
        FakeFileSystem fs;
        HistoryStore store(&fs);
        assert(store.load(finalPath, legacyPath, 100) == HistoryStore::LoadStatus::Created);
        assert(store.add("https://a.example/", "A", 100));
        assert(store.add("https://b.example/", "B", 200));
        const std::string aId = store.records()[1].id;
        const std::string bId = store.records()[0].id;
        assert(store.add("https://a.example/", "A new", 300));
        assert(store.records().size() == 2);
        assert(store.records()[0].id == aId && store.records()[0].url == "https://a.example/");
        assert(store.records()[0].title == "A new" && store.records()[0].visitedAt == 300);
        assert(store.records()[1].id == bId && store.records()[1].visitedAt == 200);
        assert(store.save());
        HistoryStore reopened(&fs);
        assert(reopened.load(finalPath, legacyPath, 400) == HistoryStore::LoadStatus::Loaded);
        assert(reopened.records().size() == 2);
        assert(reopened.records()[0].id == aId && reopened.records()[1].id == bId);
    }

    // Single-entry delete preserves every other record and relative order.
    {
        FakeFileSystem fs;
        HistoryStore store(&fs);
        assert(store.load(finalPath, legacyPath, 1) == HistoryStore::LoadStatus::Created);
        assert(store.add("https://a.example/", "A", 1));
        assert(store.add("https://b.example/", "B", 2));
        assert(store.add("https://c.example/", "C", 3));
        const std::string bId = store.records()[1].id;
        assert(store.remove(bId));
        assert(store.records().size() == 2);
        assert(store.records()[0].url == "https://c.example/");
        assert(store.records()[1].url == "https://a.example/");
        assert(!store.remove(bId) && !store.remove(""));
        assert(store.save());
        HistoryStore reopened(&fs);
        assert(reopened.load(finalPath, legacyPath, 4) == HistoryStore::LoadStatus::Loaded);
        assert(reopened.records().size() == 2);
        assert(reopened.records()[0].url == "https://c.example/");
        assert(reopened.records()[1].url == "https://a.example/");
    }

    // Unicode and JSON control characters round-trip losslessly.
    {
        FakeFileSystem fs;
        HistoryStore store(&fs);
        assert(store.load(finalPath, legacyPath, 1) == HistoryStore::LoadStatus::Created);
        const std::string url = "https://example.test/搜索?q=😀";
        const std::string title = "标题\tline\nquote\"slash\\ 😀";
        assert(store.add(url, title, 2));
        assert(store.save());
        HistoryStore reopened(&fs);
        assert(reopened.load(finalPath, legacyPath, 3) == HistoryStore::LoadStatus::Loaded);
        assert(reopened.records()[0].url == url && reopened.records()[0].title == title);
        assert(reopened.records()[0].visitedAt == 2);
    }

    // Legacy TSV migration preserves order, timestamps and data; it runs once.
    {
        FakeFileSystem fs;
        fs.files[legacyPath] = "https://a.example/\tAlpha\t1000\nhttps://b.example/\tBeta\n";
        HistoryStore store(&fs);
        assert(store.load(finalPath, legacyPath, 5000) == HistoryStore::LoadStatus::Created);
        assert(store.records().size() == 2);
        assert(store.records()[0].url == "https://a.example/" && store.records()[0].visitedAt == 1000);
        assert(store.records()[1].url == "https://b.example/" && store.records()[1].visitedAt == 5000);
        const std::string firstId = store.records()[0].id;
        fs.files[legacyPath] = "https://late.example/\tMust not return\n";
        HistoryStore reopened(&fs);
        assert(reopened.load(finalPath, legacyPath, 6000) == HistoryStore::LoadStatus::Loaded);
        assert(reopened.records().size() == 2 && reopened.records()[0].id == firstId);
    }

    // Corrupt/truncated/oversized history.json is preserved and blocks legacy
    // fallback, preventing deleted history from reappearing.
    {
        for (const std::string& corrupt : std::vector<std::string>{
                "", "{\"schema\":1", "{\"schema\":99,\"nextId\":1,\"records\":[]}",
                "{\"schema\":1,\"nextId\":1,\"records\":[{\"id\":\"history-1\"}]}"}) {
            FakeFileSystem fs;
            fs.files[finalPath] = corrupt;
            fs.files[legacyPath] = "https://legacy.example/\tLegacy\n";
            HistoryStore store(&fs);
            assert(store.load(finalPath, legacyPath, 1) == HistoryStore::LoadStatus::Invalid);
            assert(!store.loaded() && store.records().empty());
            assert(fs.files[finalPath] == corrupt && !store.save());
        }
        FakeFileSystem fs;
        fs.files[finalPath] = std::string(HistoryStore::kMaxFileBytes + 1, 'x');
        HistoryStore oversized(&fs);
        assert(oversized.load(finalPath, legacyPath, 1) == HistoryStore::LoadStatus::Invalid);
        assert(!oversized.save());
    }

    // Failed migration leaves legacy untouched; injected save failures preserve
    // the old JSON and clean up temporary files.
    {
        FakeFileSystem fs;
        const std::string legacy = "https://legacy.example/\tLegacy\n";
        fs.files[legacyPath] = legacy;
        fs.failWrite = true;
        HistoryStore store(&fs);
        assert(store.load(finalPath, legacyPath, 1) == HistoryStore::LoadStatus::Invalid);
        assert(fs.files[legacyPath] == legacy && fs.files.count(finalPath) == 0);
        fs.failWrite = false;
        HistoryStore retry(&fs);
        assert(retry.load(finalPath, legacyPath, 2) == HistoryStore::LoadStatus::Created);
        assert(retry.save());
        const std::string old = fs.files[finalPath];
        assert(retry.add("https://new.example/", "New", 3));
        fs.failReplace = true;
        assert(!retry.save() && fs.files[finalPath] == old && fs.files.count(tempPath) == 0);
        fs.failReplace = false;
        assert(retry.save() && fs.files[finalPath] != old);
    }

    // Bound the in-memory/file domain and reject invalid UTF-8/negative times.
    {
        FakeFileSystem fs;
        HistoryStore store(&fs);
        assert(store.load(finalPath, legacyPath, 1) == HistoryStore::LoadStatus::Created);
        assert(!store.add("", "x", 1));
        assert(!store.add("https://x.example/\xff", "x", 1));
        assert(!store.add("https://x.example/", "x", -1));
        assert(!store.add(std::string(HistoryStore::kMaxUrlBytes + 1, 'x'), "x", 1));
        assert(!store.add("https://x.example/", std::string(HistoryStore::kMaxTitleBytes + 1, 'x'), 1));
        for (size_t i = 0; i < HistoryStore::kMaxEntries + 10; ++i)
            assert(store.add("https://example.test/" + std::to_string(i), "T", i + 2));
        assert(store.records().size() == HistoryStore::kMaxEntries);
        assert(store.records().front().visitedAt == HistoryStore::kMaxEntries + 11);
        assert(store.clear() && !store.clear());
        assert(store.save());
    }

    std::cout << "history store tests passed\n";
}
