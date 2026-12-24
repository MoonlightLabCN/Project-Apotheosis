#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace UploadStagingPolicy {

static constexpr size_t MaxStagedFiles = 32;
static constexpr uint64_t MaxStagedBytes = 256ull * 1024 * 1024;
static constexpr uint64_t RetentionMs = 5ull * 60 * 1000;

enum class BatchStatus {
    Pending,
    Success,
    Cancelled,
    CopyError,
    LimitError,
};

struct StagedCopy {
    std::string path;
    uint64_t bytes { 0 };
};

struct PreparedCopy {
    StagedCopy copy;
    bool limitExceeded { false };
};

struct BatchSnapshot {
    BatchStatus status { BatchStatus::Pending };
    std::vector<StagedCopy> copies;
};

// Copy continuations may finish on different workers. Results are stored by
// selection index so the submitted order matches the picker order, and no
// partial successful subset can escape after any copy fails.
class SelectionBatch {
public:
    explicit SelectionBatch(size_t expected, uint64_t byteBudget = MaxStagedBytes)
        : expectedCount(expected), byteBudget(byteBudget) {}

    bool SetByteBudget(uint64_t budget)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (reservedBytes != 0)
            return false;
        byteBudget = budget;
        return true;
    }

    bool ReserveBytes(uint64_t bytes)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (bytes > byteBudget - reservedBytes)
            return false;
        reservedBytes += bytes;
        return true;
    }

    bool SetExpectedCount(size_t expected)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (completedCount != 0 || expected > MaxStagedFiles)
            return false;
        expectedCount = expected;
        results.resize(expected);
        return true;
    }

    void Cancel()
    {
        std::lock_guard<std::mutex> lock(mutex);
        cancelled = true;
    }

    void RejectLimit()
    {
        std::lock_guard<std::mutex> lock(mutex);
        limitExceeded = true;
    }

    bool Complete(size_t index, const StagedCopy& copy, bool success)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (index >= expectedCount || results[index].completed)
            return false;
        results[index].copy = success ? copy : StagedCopy {};
        results[index].success = success;
        results[index].completed = true;
        ++completedCount;
        return true;
    }

    BatchSnapshot Snapshot() const
    {
        std::lock_guard<std::mutex> lock(mutex);
        BatchSnapshot snapshot;
        if (limitExceeded && expectedCount == 0) {
            snapshot.status = BatchStatus::LimitError;
            return snapshot;
        }
        if (cancelled || expectedCount == 0) {
            snapshot.status = BatchStatus::Cancelled;
            return snapshot;
        }
        if (completedCount != expectedCount)
            return snapshot;
        if (limitExceeded) {
            snapshot.status = BatchStatus::LimitError;
            for (const auto& result : results) {
                if (result.success)
                    snapshot.copies.push_back(result.copy);
            }
            return snapshot;
        }
        for (const auto& result : results) {
            if (!result.success) {
                snapshot.status = BatchStatus::CopyError;
                snapshot.copies.clear();
                for (const auto& completed : results) {
                    if (completed.success)
                        snapshot.copies.push_back(completed.copy);
                }
                return snapshot;
            }
            snapshot.copies.push_back(result.copy);
        }
        snapshot.status = BatchStatus::Success;
        return snapshot;
    }

private:
    struct Result {
        StagedCopy copy;
        bool completed { false };
        bool success { false };
    };

    mutable std::mutex mutex;
    size_t expectedCount;
    size_t completedCount { 0 };
    bool cancelled { false };
    bool limitExceeded { false };
    uint64_t byteBudget;
    uint64_t reservedBytes { 0 };
    std::vector<Result> results { expectedCount };
};

struct StagedFile {
    StagedCopy copy;
    uint64_t generation { 0 };
    uint64_t dispatchedAt { 0 };
    bool dispatched { false };
};

// UI-thread owner for successful selections. Ready files are never eligible for
// cleanup in their own session. Dispatched files get a grace period because
// WebCore may read the blob after chooseFiles() returns. A new session makes
// consumed staging immediately eligible, but ready paths wait for consumption.
class Registry {
public:
    bool TryAdd(const std::vector<StagedCopy>& copies, uint64_t generation, uint64_t now)
    {
        if (copies.empty() || copies.size() > MaxStagedFiles - files.size())
            return false;
        uint64_t total = usedBytes;
        for (const auto& copy : copies) {
            if (copy.path.empty() || copy.bytes > MaxStagedBytes - total)
                return false;
            total += copy.bytes;
        }
        for (const auto& copy : copies) {
            StagedFile file;
            file.copy = copy;
            file.generation = generation;
            file.dispatchedAt = now;
            files.push_back(std::move(file));
            usedBytes += copy.bytes;
        }
        return true;
    }

    void MarkDispatched(const std::string& path, uint64_t now)
    {
        for (auto& file : files) {
            if (file.copy.path == path) {
                file.dispatched = true;
                file.dispatchedAt = now;
            }
        }
    }

    bool Contains(const std::string& path) const
    {
        return std::any_of(files.begin(), files.end(), [&](const StagedFile& file) {
            return file.copy.path == path;
        });
    }

    std::vector<StagedFile> Cleanup(uint64_t currentGeneration, uint64_t now)
    {
        std::vector<StagedFile> expired;
        auto iterator = files.begin();
        while (iterator != files.end()) {
            const bool retainedLongEnough = iterator->dispatched
                && now >= iterator->dispatchedAt && now - iterator->dispatchedAt >= RetentionMs;
            const bool consumedInOldSession = iterator->dispatched
                && iterator->generation != currentGeneration;
            if (consumedInOldSession || retainedLongEnough) {
                expired.push_back(std::move(*iterator));
                usedBytes -= iterator->copy.bytes;
                iterator = files.erase(iterator);
            } else {
                ++iterator;
            }
        }
        return expired;
    }

    size_t Count() const { return files.size(); }
    uint64_t Bytes() const { return usedBytes; }

private:
    std::vector<StagedFile> files;
    uint64_t usedBytes { 0 };
};

} // namespace UploadStagingPolicy
