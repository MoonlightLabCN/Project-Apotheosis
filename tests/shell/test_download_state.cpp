#include "DownloadState.h"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using Harness::DownloadRecord;
using Harness::DownloadState;
using Harness::DownloadStateMachine;

static std::string activeId(const DownloadStateMachine& machine, const std::string& url)
{
    for (const auto& record : machine.records())
        if (record.state == DownloadState::Active && record.url == url) return record.id;
    return {};
}

int main() {
    // Start persists an Active policy record; duplicate URL/filename starts are
    // suppressed without creating another record or changing the original.
    {
        DownloadStateMachine machine;
        assert(machine.start("https://a.example/file", "file.bin", 1) == DownloadStateMachine::StartResult::Started);
        const std::string id = activeId(machine, "https://a.example/file");
        assert(!id.empty() && machine.records().size() == 1);
        assert(machine.start("https://a.example/file", "other.bin", 2) == DownloadStateMachine::StartResult::Duplicate);
        assert(machine.start("https://b.example/file", "file.bin", 2) == DownloadStateMachine::StartResult::Duplicate);
        assert(machine.records().size() == 1 && machine.records()[0].updatedAt == 1);
        assert(machine.complete(id, 4096, 3));
        assert(machine.find(id)->state == DownloadState::Completed && machine.find(id)->bytes == 4096);
        // A completed URL may be downloaded again as a distinct record.
        assert(machine.start("https://a.example/file", "file(1).bin", 4) == DownloadStateMachine::StartResult::Started);
        assert(machine.records().size() == 2);
    }

    // Failure -> Retry keeps the same record ID, clears error/bytes, and moves
    // it Active. A second Retry or concurrent duplicate is rejected.
    {
        DownloadStateMachine machine;
        assert(machine.start("https://a.example/file", "file.bin", 1) == DownloadStateMachine::StartResult::Started);
        const std::string id = activeId(machine, "https://a.example/file");
        assert(machine.fail(id, -100, 2));
        assert(machine.find(id)->state == DownloadState::Failed && machine.find(id)->errorCode == -100);
        assert(machine.start("https://a.example/file", "file(1).bin", 3, id) == DownloadStateMachine::StartResult::Started);
        assert(machine.records().size() == 1 && machine.records()[0].id == id);
        assert(machine.records()[0].state == DownloadState::Active);
        assert(machine.records()[0].errorCode == 0 && machine.records()[0].bytes == 0);
        assert(machine.start("https://a.example/file", "file(2).bin", 4, id) == DownloadStateMachine::StartResult::Invalid);
        assert(machine.start("https://a.example/file", "file(2).bin", 4) == DownloadStateMachine::StartResult::Duplicate);
        assert(machine.complete(id, 8192, 5));
        assert(machine.start("https://a.example/file", "file(2).bin", 6, id) == DownloadStateMachine::StartResult::Invalid);
    }

    // Terminal/stale callbacks cannot overwrite a newer state; IDs reconstructed
    // from persistence never collide, and interrupted Active records can retry.
    {
        std::vector<DownloadRecord> persisted {
            {"download-7", "https://a.example/", "a.bin", DownloadState::Active, 0, 0, 1}
        };
        DownloadStateMachine machine(persisted);
        assert(machine.nextId() == 8);
        assert(machine.recoverInterrupted(10));
        assert(machine.find("download-7")->state == DownloadState::Failed);
        assert(machine.find("download-7")->errorCode == -4);
        assert(!machine.complete("download-7", 1, 11));
        assert(!machine.fail("download-7", -5, 11));
        assert(machine.start("https://a.example/", "a(1).bin", 12, "download-7") == DownloadStateMachine::StartResult::Started);
        assert(machine.complete("download-7", 1, 13));
        assert(!machine.complete("download-7", 2, 14));
        assert(!machine.fail("download-7", -5, 14));
        assert(machine.start("https://b.example/", "b.bin", 15) == DownloadStateMachine::StartResult::Started);
        assert(activeId(machine, "https://b.example/") == "download-8");
    }

    // Invalid inputs and record cap fail closed.
    {
        DownloadStateMachine machine;
        assert(machine.start("", "file.bin", 1) == DownloadStateMachine::StartResult::Invalid);
        assert(machine.start("https://a.example/", "", 1) == DownloadStateMachine::StartResult::Invalid);
        assert(machine.start("https://a.example/\n", "file.bin", 1) == DownloadStateMachine::StartResult::Invalid);
        assert(machine.start("https://a.example/", "file.bin", -1) == DownloadStateMachine::StartResult::Invalid);
        assert(machine.start("https://a.example/", "file.bin", 1, "missing") == DownloadStateMachine::StartResult::Invalid);
        for (size_t i = 0; i < DownloadStateMachine::kMaxRecords; ++i)
            assert(machine.start("https://example.test/" + std::to_string(i), "f" + std::to_string(i), i + 2)
                == DownloadStateMachine::StartResult::Started);
        assert(machine.start("https://overflow.example/", "overflow.bin", 1000) == DownloadStateMachine::StartResult::Invalid);
        assert(machine.records().size() == DownloadStateMachine::kMaxRecords);
        assert(machine.clear() && machine.records().empty() && !machine.clear());
    }

    std::cout << "download state tests passed\n";
}
