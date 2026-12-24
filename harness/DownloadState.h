#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Harness {

enum class DownloadState { Active, Completed, Failed };

struct DownloadRecord {
    std::string id;
    std::string url;
    std::string filename;
    DownloadState state { DownloadState::Failed };
    int errorCode { 0 };
    std::uint64_t bytes { 0 };
    std::int64_t updatedAt { 0 };
};

// Pure first-stage download policy: no filesystem, WinRT, threads, or network.
// Persistence and transfer execution live in MainPage; this class decides which
// state transitions and duplicate suppressions are legal.
class DownloadStateMachine {
public:
    static constexpr size_t kMaxRecords = 100;

    enum class StartResult { Started, Duplicate, Invalid };

    explicit DownloadStateMachine(std::vector<DownloadRecord> records = {});
    const std::vector<DownloadRecord>& records() const { return m_records; }
    const DownloadRecord* find(const std::string& id) const;

    StartResult start(const std::string& url, const std::string& filename,
                      std::int64_t now, const std::string& retryId = {});
    bool complete(const std::string& id, std::uint64_t bytes, std::int64_t now);
    bool fail(const std::string& id, int errorCode, std::int64_t now);
    bool recoverInterrupted(std::int64_t now); // persisted Active -> Failed(-4)
    bool clear();
    std::uint64_t nextId() const { return m_nextId; }

private:
    std::vector<DownloadRecord> m_records;
    std::uint64_t m_nextId { 1 };
    bool duplicateActive(const std::string& url, const std::string& filename,
                         const std::string& exceptId) const;
    DownloadRecord* mutableFind(const std::string& id);
    void observeId(const std::string& id);
};

} // namespace Harness
