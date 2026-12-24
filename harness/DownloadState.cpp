#include "DownloadState.h"

#include <algorithm>
#include <limits>

namespace Harness {
namespace {

bool validText(const std::string& text, size_t limit)
{
    if (text.empty() || text.size() > limit) return false;
    for (unsigned char c : text) if (c < 0x20 || c == 0x7f) return false;
    return true;
}

} // namespace

DownloadStateMachine::DownloadStateMachine(std::vector<DownloadRecord> records)
    : m_records(std::move(records))
{
    for (const auto& record : m_records) observeId(record.id);
}

const DownloadRecord* DownloadStateMachine::find(const std::string& id) const
{
    for (const auto& record : m_records) if (record.id == id) return &record;
    return nullptr;
}

DownloadRecord* DownloadStateMachine::mutableFind(const std::string& id)
{
    for (auto& record : m_records) if (record.id == id) return &record;
    return nullptr;
}

void DownloadStateMachine::observeId(const std::string& id)
{
    if (id.compare(0, 9, "download-") != 0) return;
    const std::string suffix = id.substr(9);
    if (suffix.empty() || suffix.find_first_not_of("0123456789") != std::string::npos) return;
    try {
        const std::uint64_t value = std::stoull(suffix);
        if (value >= m_nextId && value != std::numeric_limits<std::uint64_t>::max()) m_nextId = value + 1;
    } catch (...) {}
}

bool DownloadStateMachine::duplicateActive(const std::string& url, const std::string& filename,
                                            const std::string& exceptId) const
{
    for (const auto& record : m_records) {
        if (record.state != DownloadState::Active || record.id == exceptId) continue;
        if (record.url == url || record.filename == filename) return true;
    }
    return false;
}

DownloadStateMachine::StartResult DownloadStateMachine::start(const std::string& url,
    const std::string& filename, std::int64_t now, const std::string& retryId)
{
    if (!validText(url, 8192) || !validText(filename, 512) || now < 0) return StartResult::Invalid;
    DownloadRecord* existing = retryId.empty() ? nullptr : mutableFind(retryId);
    if (!retryId.empty() && (!existing || existing->state != DownloadState::Failed || existing->url != url))
        return StartResult::Invalid;
    if (duplicateActive(url, filename, retryId)) return StartResult::Duplicate;

    if (existing) {
        existing->filename = filename;
        existing->state = DownloadState::Active;
        existing->errorCode = 0;
        existing->bytes = 0;
        existing->updatedAt = now;
        return StartResult::Started;
    }
    if (m_records.size() >= kMaxRecords) return StartResult::Invalid;
    DownloadRecord record;
    record.id = "download-" + std::to_string(m_nextId++);
    record.url = url;
    record.filename = filename;
    record.state = DownloadState::Active;
    record.updatedAt = now;
    m_records.insert(m_records.begin(), record);
    return StartResult::Started;
}

bool DownloadStateMachine::complete(const std::string& id, std::uint64_t bytes, std::int64_t now)
{
    DownloadRecord* record = mutableFind(id);
    if (!record || record->state != DownloadState::Active || now < 0) return false;
    record->state = DownloadState::Completed;
    record->bytes = bytes;
    record->errorCode = 0;
    record->updatedAt = now;
    return true;
}

bool DownloadStateMachine::fail(const std::string& id, int errorCode, std::int64_t now)
{
    DownloadRecord* record = mutableFind(id);
    if (!record || record->state != DownloadState::Active || now < 0) return false;
    record->state = DownloadState::Failed;
    record->errorCode = errorCode;
    record->updatedAt = now;
    return true;
}

bool DownloadStateMachine::recoverInterrupted(std::int64_t now)
{
    if (now < 0) return false;
    bool changed = false;
    for (auto& record : m_records) {
        if (record.state != DownloadState::Active) continue;
        record.state = DownloadState::Failed;
        record.errorCode = -4;
        record.updatedAt = now;
        changed = true;
    }
    return changed;
}

bool DownloadStateMachine::clear()
{
    const bool changed = !m_records.empty();
    m_records.clear();
    return changed;
}

} // namespace Harness
