#include "PortPerfLog.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

bool require(bool condition, const std::string& message)
{
    if (!condition)
        std::cerr << "FAIL: " << message << '\n';
    return condition;
}

class TempDir {
public:
    TempDir()
        : path(std::filesystem::temp_directory_path()
            / ("apotheosis-perf-test-"
                + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
    {
        std::filesystem::create_directories(path);
    }

    ~TempDir()
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }

    std::filesystem::path path;
};

std::vector<std::string> readLines(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

std::vector<std::string> splitCsv(const std::string& line)
{
    std::vector<std::string> fields;
    size_t begin = 0;
    for (;;) {
        const size_t comma = line.find(',', begin);
        fields.push_back(line.substr(begin, comma == std::string::npos ? comma : comma - begin));
        if (comma == std::string::npos)
            return fields;
        begin = comma + 1;
    }
}

size_t countRows(const std::vector<std::string>& lines, const std::string& kind)
{
    size_t count = 0;
    for (size_t i = 1; i < lines.size(); ++i)
        if (splitCsv(lines[i]).size() > 1 && splitCsv(lines[i])[1] == kind)
            ++count;
    return count;
}

bool csvShapeIsStable(const std::vector<std::string>& lines)
{
    if (lines.empty())
        return false;
    const size_t columns = splitCsv(lines.front()).size();
    for (const auto& line : lines)
        if (splitCsv(line).size() != columns)
            return false;
    return true;
}

WebCorePort::PerfRow makeRow(const char* kind, double total)
{
    WebCorePort::PerfRow row;
    std::snprintf(row.kind, sizeof row.kind, "%s", kind);
    std::snprintf(row.url, sizeof row.url, "%s", "example.com");
    row.total = total;
    row.netTtfb = 7;
    row.styleLayout = 11;
    row.renderUpdate = 13;
    row.paint = 17;
    row.backing = 19;
    row.frames = 23;
    row.subOk = 29;
    row.subFail = 31;
    row.gpu = 1;
    return row;
}

bool navSnapshotSurvivesFlush(const std::filesystem::path& path)
{
    WebCorePort::PerfLog log;
    log.setPath(path.string().c_str());
    log.append(makeRow("nav", 42));
    log.flush();

    char summary[512] = {};
    const int length = log.lastNav(summary, sizeof summary);
    bool ok = require(length > 0, "completed nav must produce a summary");
    ok &= require(std::string(summary).find("total=42ms ttfb=7ms") != std::string::npos,
        "last nav must use the completed snapshot after the ring is flushed");
    ok &= require(std::string(summary).find("帧=23 子资源 ok=29 fail=31 gpu=1") != std::string::npos,
        "last nav summary must retain frame/resource/GPU fields");
    ok &= require(log.bufferedRows() == 0, "flush must drain the ring");

    log.append(makeRow("tick", 1));
    log.flush();
    log.lastNav(summary, sizeof summary);
    ok &= require(std::string(summary).find("total=42ms") != std::string::npos,
        "later non-nav rows must not replace the nav snapshot");
    const auto lines = readLines(path);
    ok &= require(lines.size() == 3 && countRows(lines, "nav") == 1 && countRows(lines, "tick") == 1,
        "nav and tick rows must each reach disk exactly once");
    return ok & csvShapeIsStable(lines);
}

bool disableFlushesBufferedTicks(const std::filesystem::path& path)
{
    WebCorePort::PerfLog log;
    log.setPath(path.string().c_str());
    log.append(makeRow("tick", 1));
    log.append(makeRow("tick", 2));
    log.append(makeRow("tick", 3));
    require(!std::filesystem::exists(path), "buffered rows must not require per-row file I/O");

    log.setPath(nullptr);
    bool ok = require(!log.enabled(), "null path must disable perf logging");
    const auto lines = readLines(path);
    ok &= require(lines.size() == 4 && countRows(lines, "tick") == 3,
        "disable must flush all buffered ticks before clearing the path");
    ok &= require(log.bufferedRows() == 0, "disable flush must drain the ring");

    log.append(makeRow("tick", 4));
    log.flush();
    ok &= require(readLines(path) == lines, "rows recorded while disabled must be ignored");
    return ok & csvShapeIsStable(lines);
}

bool reenableDoesNotDuplicateHeader(const std::filesystem::path& path)
{
    WebCorePort::PerfLog log;
    log.setPath(path.string().c_str());
    log.append(makeRow("tick", 1));
    log.setPath("");

    log.setPath(path.string().c_str());
    log.append(makeRow("tick", 2));
    log.flush();
    auto lines = readLines(path);
    bool ok = require(lines.size() == 3 && countRows(lines, "tick") == 2,
        "re-enable must append rows without losing the disabled flush");
    size_t headers = 0;
    for (const auto& line : lines)
        if (line.rfind("seq,kind,url,", 0) == 0)
            ++headers;
    ok &= require(headers == 1, "re-enable must not duplicate the CSV header");

    log.append(makeRow("nav", 50));
    log.flush();
    log.append(makeRow("nav", 99));
    log.flush();
    log.setPath(nullptr);
    char summary[512] = {};
    log.lastNav(summary, sizeof summary);
    ok &= require(std::string(summary).find("total=99ms") != std::string::npos,
        "last nav must be the newest completed nav and survive disable");
    lines = readLines(path);
    ok &= require(countRows(lines, "nav") == 2, "each completed nav must be written once");
    return ok & csvShapeIsStable(lines);
}

bool pathSwitchFlushesOldDestination(const TempDir& temp)
{
    const auto first = temp.path / "first.csv";
    const auto second = temp.path / "second.csv";
    WebCorePort::PerfLog log;
    log.setPath(first.string().c_str());
    log.append(makeRow("tick", 1));
    log.setPath(second.string().c_str());
    log.append(makeRow("tick", 2));
    log.flush();

    const auto firstLines = readLines(first);
    const auto secondLines = readLines(second);
    bool ok = require(firstLines.size() == 2 && countRows(firstLines, "tick") == 1,
        "path switch must flush buffered rows to the old file");
    ok &= require(secondLines.size() == 2 && countRows(secondLines, "tick") == 1,
        "new rows must go only to the new file");
    return ok & csvShapeIsStable(firstLines) & csvShapeIsStable(secondLines);
}

} // namespace

int main()
{
    TempDir temp;
    bool ok = true;
    ok &= navSnapshotSurvivesFlush(temp.path / "snapshot.csv");
    ok &= disableFlushesBufferedTicks(temp.path / "disable.csv");
    ok &= reenableDoesNotDuplicateHeader(temp.path / "reenable.csv");
    ok &= pathSwitchFlushesOldDestination(temp);
    if (!ok)
        return 1;
    std::cout << "perf log lifecycle tests passed\n";
    return 0;
}
