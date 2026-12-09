#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct LogTimestamp {
    std::uint16_t year{0};
    std::uint8_t month{0};
    std::uint8_t day{0};
    std::uint8_t hour{0};
    std::uint8_t minute{0};
    std::uint8_t second{0};

    friend auto operator<=>(const LogTimestamp&, const LogTimestamp&) = default;
};

struct KillEvent {
    LogTimestamp timestamp{};
    std::string mobName;
    std::uint32_t exp{0};
};

struct DamageEvent {
    LogTimestamp timestamp{};
    std::string targetName;
    std::uint32_t damage{0};
};

struct MobStats {
    std::string mobName;
    std::size_t totalKills{0};
    std::uint64_t totalExp{0};
};

std::uint16_t currentSystemYear();
std::uint16_t inferYearFromPath(const std::filesystem::path& path);
std::int64_t timestampToEpochSeconds(const LogTimestamp& ts);

std::optional<std::string> readFileToString(const std::filesystem::path& path);
std::vector<KillEvent> parseAllLogKills(std::string_view logContent,
                                        std::uint16_t baseYear = 0);
std::vector<DamageEvent> parseAllLogDamage(std::string_view logContent,
                                           std::uint16_t baseYear = 0);
std::optional<LogTimestamp> parseTimestamp(std::string_view timestamp,
                                           std::uint16_t baseYear = 0);
std::optional<std::string> extractMobName(std::string_view rMobName);
std::optional<std::string> extractDamageTarget(std::string_view afterDamageNum);
std::uint32_t extractExp(std::string_view afterKill);

using ParseFileCallBack =
    std::function<void(std::size_t fileIndex, std::size_t totalFiles,
                       const std::filesystem::path& filePath,
                       std::vector<KillEvent>&& killEvents)>;

using ParseFullFileCallBack = std::function<void(
    std::size_t fileIndex, std::size_t totalFiles,
    const std::filesystem::path& filePath, std::vector<KillEvent>&& killEvents,
    std::vector<DamageEvent>&& damageEvents)>;

void parseLogFileStream(const std::vector<std::filesystem::path>& paths,
                        const ParseFileCallBack& onFileParsed,
                        const std::atomic<bool>* cancelTok = nullptr);

void parseLogFileStreamFull(const std::vector<std::filesystem::path>& paths,
                            const ParseFullFileCallBack& onFileParsed,
                            const std::atomic<bool>* cancelTok = nullptr);