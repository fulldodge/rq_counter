#include "parser.hpp"

#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
constexpr std::string_view kTrOpen = "<TR";
constexpr std::string_view kTitleAttr = "title='";

constexpr std::string_view kKillMarkers[] = {" погибает.", " dies."};
constexpr std::string_view kExpPrefixes[] = {"Получено опыта:",
                                             "Experience obtained:"};
constexpr std::string_view kDamageMarkers[] = {" нанесли ", " dealt "};
constexpr std::string_view kTargetMarkers[] = {"Цель:", "Target:"};

template <std::size_t N>
std::optional<std::pair<std::size_t, std::string_view>> findMarker(
    std::string_view text, const std::string_view (&markers)[N],
    std::size_t fromPos = 0) noexcept {
    for (std::string_view marker : markers) {
        const std::size_t pos = text.find(marker, fromPos);
        if (pos != std::string_view::npos) {
            return std::pair<std::size_t, std::string_view>{pos, marker};
        }
    }
    return std::nullopt;
}

bool extractRecordTimestamp(std::string_view logContent, std::size_t& pos,
                            std::string_view& record, std::size_t& afterDatePos,
                            LogTimestamp& outTs) {
    while (true) {
        const auto trPos = logContent.find(kTrOpen, pos);
        if (trPos == std::string_view::npos) {
            return false;
        }
        const auto nextTrPos = logContent.find(kTrOpen, trPos + kTrOpen.size());
        const auto recordEnd = (nextTrPos == std::string_view::npos)
                                   ? logContent.size()
                                   : nextTrPos;

        record = logContent.substr(trPos, recordEnd - trPos);
        pos = recordEnd;

        const auto keyPos = record.find(kTitleAttr);
        if (keyPos == std::string_view::npos) {
            continue;
        }

        const std::size_t startDate = keyPos + kTitleAttr.size();
        const auto endDate = record.find('\'', startDate);
        if (endDate == std::string_view::npos) {
            continue;
        }

        auto ts =
            parseTimestamp(record.substr(startDate, endDate - startDate), 0);
        if (!ts) {
            continue;
        }

        outTs = *ts;
        afterDatePos = endDate + 1;
        return true;
    }
}

void applyYearRollover(std::vector<LogTimestamp*>& timestamps,
                       std::uint16_t fallbackYear) {
    const std::uint16_t startYear =
        fallbackYear > 0 ? fallbackYear : currentSystemYear();
    std::uint16_t curYear = startYear;
    int prevMonth = -1;

    for (LogTimestamp* ts : timestamps) {
        if (!ts) {
            continue;
        }
        if (ts->year == 0) {
            if (prevMonth == 12 && ts->month == 1) {
                ++curYear;
            }
            ts->year = curYear;
        } else {
            curYear = ts->year;
        }
        prevMonth = ts->month;
    }
}
}  // namespace

namespace fs = std::filesystem;

std::uint16_t currentSystemYear() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm tmBuf{};
#if defined(_WIN32)
    localtime_s(&tmBuf, &tt);
#else
    localtime_r(&tt, &tmBuf);
#endif
    return static_cast<std::uint16_t>(tmBuf.tm_year + 1900);
}

std::uint16_t inferYearFromPath(const fs::path& path) {
    const std::string name = path.filename().string();
    for (std::size_t i = 0; i + 4 <= name.size(); ++i) {
        if (std::isdigit(static_cast<unsigned char>(name[i])) &&
            std::isdigit(static_cast<unsigned char>(name[i + 1])) &&
            std::isdigit(static_cast<unsigned char>(name[i + 2])) &&
            std::isdigit(static_cast<unsigned char>(name[i + 3]))) {
            const bool leftOk =
                (i == 0) ||
                !std::isdigit(static_cast<unsigned char>(name[i - 1]));
            const bool rightOk =
                (i + 4 == name.size()) ||
                !std::isdigit(static_cast<unsigned char>(name[i + 4]));
            if (leftOk && rightOk) {
                int yearVal = 0;
                const char* begin = name.data() + i;
                auto [ptr, ec] = std::from_chars(begin, begin + 4, yearVal);
                if (ec == std::errc{} && yearVal >= 1990 && yearVal <= 2100) {
                    return static_cast<std::uint16_t>(yearVal);
                }
            }
        }
    }
    return currentSystemYear();
}

std::int64_t timestampToEpochSeconds(const LogTimestamp& ts) {
    std::tm tmVal{};
    tmVal.tm_year =
        (ts.year > 0 ? static_cast<int>(ts.year) : currentSystemYear()) - 1900;
    tmVal.tm_mon = static_cast<int>(ts.month) - 1;
    tmVal.tm_mday = static_cast<int>(ts.day);
    tmVal.tm_hour = static_cast<int>(ts.hour);
    tmVal.tm_min = static_cast<int>(ts.minute);
    tmVal.tm_sec = static_cast<int>(ts.second);
    tmVal.tm_isdst = -1;

    const std::time_t localEpoch = std::mktime(&tmVal);
    return static_cast<std::int64_t>(localEpoch);
}

std::optional<std::string> readFileToString(const fs::path& path) {
    std::error_code ec;
    const auto fsize = fs::file_size(path, ec);
    if (ec) {
        return std::nullopt;
    }

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) {
        return std::nullopt;
    }

    std::string content;
    content.resize(static_cast<std::size_t>(fsize));

    if (fsize > 0 &&
        !file.read(content.data(), static_cast<std::streamsize>(fsize))) {
        return std::nullopt;
    }

    return content;
}

std::optional<LogTimestamp> parseTimestamp(std::string_view timestamp,
                                           std::uint16_t baseYear) {
    LogTimestamp ts{};
    ts.year = baseYear;

    const char* ptr = timestamp.data();
    const char* last = timestamp.data() + timestamp.size();

    auto parseField = [&](auto& field,
                          int minVal,
                          int maxVal,
                          char expectedSep = '\0') -> bool {
        int value{0};
        auto [nextPtr, ec] = std::from_chars(ptr, last, value);
        if (ec != std::errc{} || value < minVal || value > maxVal) {
            return false;
        }
        ptr = nextPtr;

        if (expectedSep != '\0') {
            if (ptr == last || *ptr != expectedSep) {
                return false;
            }
            ++ptr;
        }
        field = static_cast<std::decay_t<decltype(field)>>(value);
        return true;
    };

    if (!parseField(ts.month, 1, 12, '/'))
        return std::nullopt;
    if (!parseField(ts.day, 1, 31, ' '))
        return std::nullopt;
    if (!parseField(ts.hour, 0, 23, ':'))
        return std::nullopt;
    if (!parseField(ts.minute, 0, 59, ':'))
        return std::nullopt;
    if (!parseField(ts.second, 0, 59))
        return std::nullopt;
    if (ptr != last) {
        return std::nullopt;
    }

    return ts;
}

std::optional<std::string> extractMobName(std::string_view rMobName) {
    if (const auto tagPos = rMobName.rfind('<');
        tagPos != std::string_view::npos) {
        rMobName.remove_prefix(tagPos + 1);
    }

    std::string mobName;
    mobName.reserve(rMobName.size());

    bool prevSpace{false};

    for (char ch : rMobName) {
        const bool inSpace =
            (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r');
        if (inSpace) {
            prevSpace = true;
            continue;
        }
        if (prevSpace && !mobName.empty()) {
            mobName.push_back(' ');
        }

        mobName.push_back(ch);
        prevSpace = false;
    }
    if (mobName.empty()) {
        return std::nullopt;
    }
    return mobName;
}

std::optional<std::string> extractDamageTarget(
    std::string_view afterDamageNum) {
    const auto found = findMarker(afterDamageNum, kTargetMarkers);
    if (!found) {
        return std::nullopt;
    }

    const std::size_t nameStart = found->first + found->second.size();
    if (nameStart >= afterDamageNum.size()) {
        return std::nullopt;
    }

    std::string_view rawTarget = afterDamageNum.substr(nameStart);
    if (const auto tagEnd = rawTarget.find('<');
        tagEnd != std::string_view::npos) {
        rawTarget = rawTarget.substr(0, tagEnd);
    }

    return extractMobName(rawTarget);
}

std::uint32_t extractExp(std::string_view afterKill) {
    const auto found = findMarker(afterKill, kExpPrefixes);
    if (!found) {
        return 0;
    }

    const char* last = afterKill.data() + afterKill.size();
    const char* ptr = afterKill.data() + found->first + found->second.size();

    while (ptr < last && (*ptr < '0' || *ptr > '9')) {
        ++ptr;
    }
    if (ptr == last) {
        return 0;
    }

    std::uint64_t expVal{0};
    auto [nextPtr, ec] = std::from_chars(ptr, last, expVal);
    if (ec != std::errc{}) {
        return 0;
    }
    // just to prevent crash
    if (expVal > (std::numeric_limits<std::uint32_t>::max)()) {
        return (std::numeric_limits<std::uint32_t>::max)();
    }
    return static_cast<std::uint32_t>(expVal);
}

std::vector<KillEvent> parseAllLogKills(std::string_view logContent,
                                        std::uint16_t baseYear) {
    std::vector<KillEvent> events;
    std::vector<LogTimestamp*> tsOrder;
    std::size_t pos = 0;

    std::string_view record;
    std::size_t afterDatePos = 0;
    LogTimestamp ts{};

    while (extractRecordTimestamp(logContent, pos, record, afterDatePos, ts)) {
        const auto found = findMarker(record, kKillMarkers, afterDatePos);
        if (!found) {
            continue;
        }

        const auto [killPos, usedMarker] = *found;
        const auto nameStart = record.rfind('>', killPos);
        if (nameStart == std::string_view::npos || nameStart + 1 >= killPos) {
            continue;
        }

        const std::string_view rMobName =
            record.substr(nameStart + 1, killPos - (nameStart + 1));
        if (auto localMobName = extractMobName(rMobName)) {
            KillEvent event;
            event.timestamp = ts;
            event.mobName = std::move(*localMobName);

            const auto pKillStart = killPos + usedMarker.size();
            const std::string_view afterKill =
                (pKillStart < record.size() ? record.substr(pKillStart)
                                            : std::string_view{});
            event.exp = extractExp(afterKill);
            events.push_back(std::move(event));
        }
    }

    tsOrder.reserve(events.size());
    for (auto& ev : events) {
        tsOrder.push_back(&ev.timestamp);
    }
    applyYearRollover(tsOrder, baseYear);

    return events;
}

std::vector<DamageEvent> parseAllLogDamage(std::string_view logContent,
                                           std::uint16_t baseYear) {
    std::vector<DamageEvent> events;
    std::vector<LogTimestamp*> tsOrder;
    std::size_t pos = 0;

    std::string_view record;
    std::size_t afterDatePos = 0;
    LogTimestamp ts{};

    while (extractRecordTimestamp(logContent, pos, record, afterDatePos, ts)) {
        const auto found = findMarker(record, kDamageMarkers, afterDatePos);
        if (!found) {
            continue;
        }

        const auto [dmgPos, usedMarker] = *found;
        const char* last = record.data() + record.size();
        const char* ptr = record.data() + dmgPos + usedMarker.size();
        while (ptr < last && (*ptr < '0' || *ptr > '9')) {
            ++ptr;
        }
        if (ptr >= last) {
            continue;
        }

        std::uint64_t rawDmg = 0;
        auto [nextPtr, ec] = std::from_chars(ptr, last, rawDmg);
        if (ec != std::errc{} || rawDmg == 0) {
            continue;
        }

        const std::size_t afterNumOffset =
            static_cast<std::size_t>(nextPtr - record.data());
        auto cleanedTarget = extractDamageTarget(record.substr(afterNumOffset));
        if (!cleanedTarget || cleanedTarget->empty()) {
            continue;
        }

        DamageEvent ev;
        ev.timestamp = ts;
        ev.targetName = std::move(*cleanedTarget);
        ev.damage = rawDmg > (std::numeric_limits<std::uint32_t>::max)()
                        ? (std::numeric_limits<std::uint32_t>::max)()
                        : static_cast<std::uint32_t>(rawDmg);
        events.push_back(std::move(ev));
    }

    tsOrder.reserve(events.size());
    for (auto& ev : events) {
        tsOrder.push_back(&ev.timestamp);
    }
    applyYearRollover(tsOrder, baseYear);

    return events;
}

void parseLogFileStream(const std::vector<fs::path>& paths,
                        const ParseFileCallBack& onFileParsed,
                        const std::atomic<bool>* cancelTok) {
    parseLogFileStreamFull(
        paths,
        [&onFileParsed](std::size_t idx,
                        std::size_t total,
                        const fs::path& p,
                        std::vector<KillEvent>&& kills,
                        std::vector<DamageEvent>&& /*damages*/) {
            if (onFileParsed) {
                onFileParsed(idx, total, p, std::move(kills));
            }
        },
        cancelTok);
}

void parseLogFileStreamFull(const std::vector<fs::path>& paths,
                            const ParseFullFileCallBack& onFileParsed,
                            const std::atomic<bool>* cancelTok) {
    const auto total = paths.size();

    for (std::size_t i = 0; i < total; ++i) {
        if (cancelTok && cancelTok->load(std::memory_order_relaxed)) {
            break;
        }

        std::vector<KillEvent> fileKills;
        std::vector<DamageEvent> fileDamages;
        std::error_code ec;

        if (fs::exists(paths[i], ec) && fs::is_regular_file(paths[i], ec)) {
            if (auto content = readFileToString(paths[i])) {
                const std::uint16_t fileYear = inferYearFromPath(paths[i]);
                fileKills = parseAllLogKills(*content, fileYear);
                fileDamages = parseAllLogDamage(*content, fileYear);
            }
        }

        if (onFileParsed) {
            onFileParsed(i,
                         total,
                         paths[i],
                         std::move(fileKills),
                         std::move(fileDamages));
        }
    }
}