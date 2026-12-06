#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

enum class SortBy {
    ExpDesc,
    KillsDesc,
    NameAsc
};

struct LogTimestamp {
    std::uint16_t year{0};
    std::uint8_t month{0};
    std::uint8_t day{0};
    std::uint8_t hour{0};
    std::uint8_t minute{0};
    std::uint8_t second{0};
};

struct KillEvent {
    LogTimestamp timestamp{};
    std::string mobName;
    std::uint64_t exp;
};

struct MobStats {
    std::string mobName;
    std::size_t totalKills{0};
    std::uint64_t totalExp;
};

constexpr bool operator<(const LogTimestamp& a,
                         const LogTimestamp& b) noexcept {
    if (a.year != b.year)
        return a.year < b.year;
    if (a.month != b.month)
        return a.month < b.month;
    if (a.day != b.day)
        return a.day < b.day;
    if (a.hour != b.hour)
        return a.hour < b.hour;
    if (a.minute != b.minute)
        return a.minute < b.minute;
    return a.second < b.second;
}

constexpr bool operator<=(const LogTimestamp& a,
                          const LogTimestamp& b) noexcept {
    return !(b < a);
}

constexpr bool operator!=(const LogTimestamp& a,
                          const LogTimestamp& b) noexcept {
    return (a < b) || (b < a);
}

// debug
template <>
struct std::formatter<LogTimestamp, char> {
    constexpr auto parse(std::format_parse_context& ctx) { return ctx.begin(); }

    auto format(const LogTimestamp& ts, std::format_context& ctx) const {
        return std::format_to(ctx.out(),
                              "{:02}/{:02} {:02}:{:02}:{:02}",
                              ts.month,
                              ts.day,
                              ts.hour,
                              ts.minute,
                              ts.second);
    }
};

std::optional<std::string> readFileToString(const std::filesystem::path& path);
std::vector<KillEvent> parseAllLogKills(std::string_view str);
std::optional<LogTimestamp> parseTimestamp(std::string_view timestamp);
std::optional<std::string> extractMobName(std::string_view timestamp);
std::uint64_t extractExp(std::string_view afterKill);

using ParseFileCallBack =
    std::function<void(std::size_t fileIndex, std::size_t totalFiles,
                       const std::filesystem::path& filePath,
                       std::vector<KillEvent>&& fileEvents)>;

void parseLogFileStream(const std::vector<std::filesystem::path>& paths,
                        const ParseFileCallBack& onFileParsed,
                        const std::atomic<bool>* cancelTok = nullptr);

std::vector<KillEvent> filterKillsByRange(const std::vector<KillEvent>& events,
                                          const LogTimestamp& from,
                                          const LogTimestamp& to);

void sortKillsByTimestamp(std::vector<KillEvent>& events);

std::vector<KillEvent> filterAndSortKills(const std::vector<KillEvent>& events,
                                          const LogTimestamp& from,
                                          const LogTimestamp& to);

std::vector<KillEvent> removeDublicateKills(
    const std::vector<KillEvent>& events);
std::vector<MobStats> sortByMob(const std::vector<KillEvent>& events,
                                SortBy sortBy = SortBy::KillsDesc);