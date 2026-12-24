#include "UploadStagingPolicy.h"

#include <iostream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Check(bool condition, const std::string& message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

UploadStagingPolicy::StagedCopy Copy(const std::string& path, uint64_t bytes)
{
    UploadStagingPolicy::StagedCopy copy;
    copy.path = path;
    copy.bytes = bytes;
    return copy;
}

} // namespace

int main()
{
    using namespace UploadStagingPolicy;

    {
        SelectionBatch batch(3);
        Check(batch.Complete(2, Copy("third", 3), true), "third copy records");
        Check(batch.Complete(0, Copy("first", 1), true), "first copy records");
        Check(batch.Snapshot().status == BatchStatus::Pending, "batch waits for every copy");
        Check(batch.Complete(1, Copy("second", 2), true), "second copy records");
        auto snapshot = batch.Snapshot();
        Check(snapshot.status == BatchStatus::Success, "all-success batch succeeds");
        Check(snapshot.copies.size() == 3, "all-success keeps every path");
        Check(snapshot.copies[0].path == "first" && snapshot.copies[1].path == "second"
            && snapshot.copies[2].path == "third", "selection order is preserved");
    }
    {
        SelectionBatch batch(3);
        batch.Complete(0, Copy("first", 1), true);
        batch.Complete(1, Copy("failed", 2), false);
        Check(batch.Snapshot().status == BatchStatus::Pending, "failure waits for remaining copies");
        batch.Complete(2, Copy("third", 3), true);
        auto snapshot = batch.Snapshot();
        Check(snapshot.status == BatchStatus::CopyError, "one failure rejects the batch");
        Check(snapshot.copies.size() == 2 && snapshot.copies[0].path == "first"
            && snapshot.copies[1].path == "third", "failed batch retains only successful copies for cleanup");
    }
    {
        SelectionBatch batch(2);
        batch.Complete(0, Copy("one", 1), false);
        batch.Complete(1, Copy("two", 2), false);
        auto snapshot = batch.Snapshot();
        Check(snapshot.status == BatchStatus::CopyError && snapshot.copies.empty(),
            "all-failure rejects without paths");
    }
    {
        SelectionBatch batch(0);
        Check(batch.Snapshot().status == BatchStatus::Cancelled, "empty selection is cancellation");
        Check(batch.SetExpectedCount(2), "multi-select count can be assigned before copies");
        batch.Complete(0, Copy("one", 1), true);
        batch.Complete(1, Copy("two", 2), true);
        Check(batch.Snapshot().status == BatchStatus::Success, "count-known multi-select succeeds");
    }
    {
        SelectionBatch batch(2);
        batch.Cancel();
        Check(batch.Snapshot().status == BatchStatus::Cancelled, "explicit cancel wins");
    }
    {
        SelectionBatch batch(0);
        batch.RejectLimit();
        Check(batch.Snapshot().status == BatchStatus::LimitError, "selection count limit is explicit");
    }
    {
        SelectionBatch batch(2, 10);
        Check(batch.ReserveBytes(6), "first byte reservation succeeds");
        Check(!batch.ReserveBytes(5), "byte budget rejects overflow before copying");
        batch.RejectLimit();
        Check(batch.Snapshot().status == BatchStatus::Pending,
            "byte limit waits for other copies before cleanup");
        batch.Complete(0, Copy("small", 6), true);
        batch.Complete(1, Copy("rejected", 5), false);
        auto snapshot = batch.Snapshot();
        Check(snapshot.status == BatchStatus::LimitError && snapshot.copies.size() == 1
            && snapshot.copies[0].path == "small", "limit cleanup retains only copied files");
    }

    Registry registry;
    std::vector<StagedCopy> first = { Copy("ready", 10) };
    Check(registry.TryAdd(first, 7, 1000), "ready selection registers");
    Check(registry.Contains("ready") && registry.Count() == 1 && registry.Bytes() == 10,
        "registry tracks path and bytes");
    Check(registry.Cleanup(7, 1000 + RetentionMs - 1).empty(), "ready paths survive retention in session");
    registry.MarkDispatched("ready", 2000);
    Check(registry.Cleanup(7, 2000 + RetentionMs - 1).empty(), "dispatched paths keep read grace period");
    auto expired = registry.Cleanup(7, 2000 + RetentionMs);
    Check(expired.size() == 1 && expired[0].copy.path == "ready", "dispatched path expires after grace");
    Check(registry.Count() == 0 && registry.Bytes() == 0, "cleanup releases accounting");

    Check(registry.TryAdd(first, 8, 3000), "new-session selection registers");
    Check(registry.Cleanup(9, 3001).empty(), "old-session ready path survives until engine consumption");
    registry.MarkDispatched("ready", 3001);
    expired = registry.Cleanup(9, 3001);
    Check(expired.size() == 1, "consumed old-session path is immediately eligible");

    std::vector<StagedCopy> bounded = { Copy("bounded", MaxStagedBytes) };
    Check(registry.TryAdd(bounded, 10, 4000), "exact byte budget accepted");
    Check(!registry.TryAdd({ Copy("overflow", 1) }, 10, 4000), "byte overflow rejected");
    Check(registry.Count() == 1 && registry.Bytes() == MaxStagedBytes,
        "failed reservation leaves registry unchanged");
    registry.MarkDispatched("bounded", 4000);
    registry.Cleanup(11, 4001);

    std::vector<StagedCopy> tooMany;
    for (size_t i = 0; i < MaxStagedFiles + 1; ++i)
        tooMany.push_back(Copy("file" + std::to_string(i), 1));
    Check(!registry.TryAdd(tooMany, 12, 5000), "file-count overflow rejected");
    Check(registry.Count() == 0, "failed count reservation is atomic");

    if (failures)
        return 1;
    std::cout << "upload staging selection and cleanup cases passed\n";
    return 0;
}
