#include "parser.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {
constexpr std::string_view kTrOpen = "<TR";
constexpr std::string_view kTitleAttr = "title='";
constexpr std::string_view kKillMarker = " погибает.";
constexpr std::string_view kExpPrefix = "Получено опыта:";
};  // namespace

namespace {
std::string makeEventKey(const KillEvent& ev) {
    std::string key;
    key.reserve(32 + ev.mobName.size());
    key.append(reinterpret_cast<const char*>(&ev.timestamp.year),
               sizeof(ev.timestamp.year));
    key.push_back(static_cast<char>(ev.timestamp.month));
    key.push_back(static_cast<char>(ev.timestamp.day));
    key.push_back(static_cast<char>(ev.timestamp.hour));
    key.push_back(static_cast<char>(ev.timestamp.minute));
    key.push_back(static_cast<char>(ev.timestamp.second));
    key.append(reinterpret_cast<const char*>(&ev.exp), sizeof(ev.exp));
    key.append(ev.mobName);
    return key;
}
}  // namespace

namespace fs = std::filesystem;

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

std::vector<KillEvent> parseAllLogKills(std::string_view logContent) {
    std::vector<KillEvent> events;
    size_t pos = 0;
    while (true) {
        const auto trPos = logContent.find(kTrOpen, pos);
        if (trPos == std::string_view::npos) {
            break;
        }
        auto nextTrPos = logContent.find(kTrOpen, trPos + kTrOpen.size());

        auto recordEnd =
            (nextTrPos == std::string::npos) ? logContent.size() : nextTrPos;

        const std::string_view record =
            logContent.substr(trPos, recordEnd - trPos);
        pos = recordEnd;

        // parsing time from title='...'
        const auto keyPos = record.find(kTitleAttr);
        if (keyPos == std::string_view::npos) {
            continue;
        }

        const size_t startDate = keyPos + kTitleAttr.size();
        const auto endDate = record.find('\'', startDate);
        if (endDate == std::string::npos) {
            continue;
        }

        const std::string_view rTimestamp =
            record.substr(startDate, endDate - startDate);
        auto ts = parseTimestamp(rTimestamp);
        if (!ts) {
            continue;
        }

        // search for death marker
        const auto killPos = record.find(kKillMarker, endDate);
        if (killPos == std::string_view::npos) {
            continue;
        }

        const auto nameStart = record.rfind('>', killPos);
        if (nameStart == std::string::npos || nameStart + 1 > killPos) {
            continue;
        }
        const std::string_view rMobName =
            record.substr(nameStart + 1, killPos - (nameStart + 1));

        // mobname
        if (auto localMobName = extractMobName(rMobName)) {
            KillEvent event;
            event.timestamp = *ts;
            event.mobName = std::move(*localMobName);

            const auto pKillStart = killPos + kKillMarker.size();
            const std::string_view afterKill =
                (pKillStart < record.size() ? record.substr(pKillStart)
                                            : std::string_view{});
            event.exp = extractExp(afterKill);
            events.push_back(std::move(event));
        }
    }

    return events;
}

std::optional<LogTimestamp> parseTimestamp(std::string_view timestamp) {
    LogTimestamp ts{};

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
    if (const auto tagPos = rMobName.rfind('<'); tagPos != std::string::npos) {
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
};

std::uint64_t extractExp(std::string_view afterKill) {
    const auto pos = afterKill.find(kExpPrefix);
    if (pos == std::string_view::npos) {
        return 0;
    }

    const char* last = afterKill.data() + afterKill.size();
    const char* ptr = afterKill.data() + pos + kExpPrefix.size();

    while (ptr < last && (*ptr < '0' || *ptr > '9')) {
        ++ptr;
    }

    if (ptr == last) {
        return 0;
    }

    std::uint64_t totalExp{0};
    auto [nextPtr, ec] = std::from_chars(ptr, last, totalExp);
    if (ec != std::errc{}) {
        return 0;
    }

    return totalExp;
}

void parseLogFileStream(const std::vector<fs::path>& paths,
                        const ParseFileCallBack& onFileParsed,
                        const std::atomic<bool>* cancelTok) {
    const auto total = paths.size();

    for (size_t i = 0; i < total; ++i) {
        if (cancelTok && cancelTok->load(std::memory_order_relaxed)) {
            break;
        }

        std::vector<KillEvent> fileEvents;
        std::error_code ec;

        if (fs::exists(paths[i], ec) && fs::is_regular_file(paths[i], ec)) {
            if (auto content = readFileToString(paths[i])) {
                fileEvents = parseAllLogKills(*content);
            }
        }
        if (onFileParsed) {
            onFileParsed(i, total, paths[i], std::move(fileEvents));
        }
    }
}

std::vector<KillEvent> filterKillsByRange(const std::vector<KillEvent>& events,
                                          const LogTimestamp& from,
                                          const LogTimestamp& to) {
    std::vector<KillEvent> filtered;

    filtered.reserve(events.size());

    for (const auto& ev : events) {
        if (from <= ev.timestamp && ev.timestamp <= to) {
            filtered.push_back(ev);
        }
    }

    return filtered;
}

void sortKillsByTimestamp(std::vector<KillEvent>& events) {
    std::sort(events.begin(),
              events.end(),
              [](const KillEvent& a, const KillEvent& b) {
                  if (a.timestamp != b.timestamp) {
                      return a.timestamp < b.timestamp;
                  }
                  if (a.mobName != b.mobName) {
                      return a.mobName < b.mobName;
                  }
                  return a.exp < b.exp;
              });
}

std::vector<KillEvent> filterAndSortKills(const std::vector<KillEvent>& events,
                                          const LogTimestamp& from,
                                          const LogTimestamp& to) {
    auto result = filterKillsByRange(events, from, to);
    sortKillsByTimestamp(result);
    return result;
}

std::vector<KillEvent> removeDublicateKills(
    const std::vector<KillEvent>& events) {
    std::vector<KillEvent> uniqueEvents;
    uniqueEvents.reserve(events.size());
    std::unordered_set<std::string> seen;
    seen.reserve(events.size());
    for (const auto& ev : events) {
        if (seen.insert(makeEventKey(ev)).second) {
            uniqueEvents.push_back(ev);
        }
    }
    return uniqueEvents;
}

std::vector<MobStats> sortByMob(const std::vector<KillEvent>& events,
                                SortBy sortBy) {
    std::unordered_map<std::string, MobStats> statsMap;
    statsMap.reserve(events.size());

    for (const auto& ev : events) {
        auto& st = statsMap[ev.mobName];
        if (st.mobName.empty()) {
            st.mobName = ev.mobName;
        }
        ++st.totalKills;
        st.totalExp += ev.exp;
    }
    std::vector<MobStats> result;
    result.reserve(statsMap.size());
    for (auto& [_, st] : statsMap) {
        result.push_back(std::move(st));
    }

    std::sort(result.begin(),
              result.end(),
              [sortBy](const MobStats& a, const MobStats& b) {
                  switch (sortBy) {
                      case SortBy::KillsDesc:
                          if (a.totalKills != b.totalKills)
                              return a.totalKills > b.totalKills;
                          if (a.totalExp != b.totalExp)
                              return a.totalExp > b.totalExp;
                          return a.mobName < b.mobName;

                      case SortBy::ExpDesc:
                          if (a.totalExp != b.totalExp)
                              return a.totalExp > b.totalExp;
                          if (a.totalKills != b.totalKills)
                              return a.totalKills > b.totalKills;
                          return a.mobName < b.mobName;

                      case SortBy::NameAsc:
                          return a.mobName < b.mobName;
                  }
                  return a.mobName < b.mobName;
              });
    return result;
}