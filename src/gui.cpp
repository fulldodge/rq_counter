#include "SDL3/SDL_dialog.h"
#include "gui.hpp"
#include "imgui.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {
constexpr std::int64_t kFightGapSeconds = 15;

std::string formatFightLabel(const LogTimestamp& ts) {
    char buf[32]{};
    std::snprintf(buf,
                  sizeof(buf),
                  "%02u/%02u %02u:%02u:%02u",
                  static_cast<unsigned>(ts.month),
                  static_cast<unsigned>(ts.day),
                  static_cast<unsigned>(ts.hour),
                  static_cast<unsigned>(ts.minute),
                  static_cast<unsigned>(ts.second));
    return std::string(buf);
}

bool isSameCalendarDayAsNow(const LogTimestamp& ts) {
    const auto now = std::chrono::system_clock::now();
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm nowTm{};
#if defined(_WIN32)
    localtime_s(&nowTm, &tt);
#else
    localtime_r(&tt, &nowTm);
#endif
    const int curYear = nowTm.tm_year + 1900;
    const int curMonth = nowTm.tm_mon + 1;
    const int curDay = nowTm.tm_mday;

    const int evYear = ts.year > 0 ? static_cast<int>(ts.year) : curYear;
    return evYear == curYear && static_cast<int>(ts.month) == curMonth &&
           static_cast<int>(ts.day) == curDay;
}

DpsFightSummary buildFightSummary(const std::vector<DamageEvent>& hits) {
    const auto& firstEv = hits.front();
    const auto& lastEv = hits.back();

    const std::int64_t diffSec = timestampToEpochSeconds(lastEv.timestamp) -
                                 timestampToEpochSeconds(firstEv.timestamp);
    const std::uint32_t durationSec =
        diffSec > 0 ? static_cast<std::uint32_t>(diffSec) : 1U;

    std::uint64_t totalDamage = 0;
    std::uint64_t maxHit = 0;
    for (const auto& h : hits) {
        const std::uint64_t d = h.damage;
        totalDamage += d;
        if (d > maxHit) {
            maxHit = d;
        }
    }

    DpsFightSummary summary;
    summary.timeLabel = formatFightLabel(firstEv.timestamp);
    summary.totalDamage = totalDamage;
    summary.durationSec = durationSec;
    summary.dps = totalDamage / durationSec;
    summary.maxHit = maxHit;
    summary.isToday = isSameCalendarDayAsNow(firstEv.timestamp);
    return summary;
}

std::vector<DpsFightSummary> collectVisibleFights(const DpsTargetGroup& group,
                                                  bool todayOnly) {
    std::vector<DpsFightSummary> out;
    out.reserve(group.fights.size());
    for (const auto& f : group.fights) {
        if (!todayOnly || f.isToday) {
            out.push_back(f);
        }
    }
    return out;
}
}  // namespace

void loadCyrillicFont(float fontSize = 18.0f) {
    ImGuiIO& io = ImGui::GetIO();

    const char* candidates[] = {
        "assets/NotoSans-Regular.ttf",                      // local
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",  // Debian/Ubuntu
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",       // Arch/Fedora
        "C:\\Windows\\Fonts\\segoeui.ttf",                  // Windows
        "/System/Library/Fonts/Supplemental/Arial.ttf"      // macOS
    };

    for (const char* path : candidates) {
        if (std::filesystem::exists(path)) {
            io.Fonts->AddFontFromFileTTF(
                path, fontSize, nullptr, io.Fonts->GetGlyphRangesCyrillic());
            return;
        }
    }
}

void AppGui::renderFrame() {
    pollWorkerBatches();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);

    ImGuiWindowFlags winFlags = ImGuiWindowFlags_NoDecoration |
                                ImGuiWindowFlags_NoMove |
                                ImGuiWindowFlags_NoSavedSettings;

    ImGui::Begin("RQ Counter", nullptr, winFlags);

    ImGui::SetNextItemWidth(420.0f);
    ImGui::InputText("##filepath", _pathInputBuf, sizeof(_pathInputBuf));
    ImGui::SameLine();

    if (!_isParsing.load()) {
        if (ImGui::Button("Analyze")) {
            std::vector<std::filesystem::path> paths;
            if (_pathInputBuf[0] != '\0') {
                paths.emplace_back(_pathInputBuf);
            } else {
                paths = _filePaths;
            }
            if (!paths.empty()) {
                startParsing(paths);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Browse...")) {
            static const SDL_DialogFileFilter filters[] = {
                {"HTML logs", "htm;html"},
                {"All files", "*"},
            };
            SDL_ShowOpenFileDialog(
                [](void* userdata,
                   const char* const* filelist,
                   int /*filter*/) {
                    auto* gui = static_cast<AppGui*>(userdata);
                    if (!filelist || !*filelist) {
                        return;
                    }
                    std::vector<std::filesystem::path> chosen;
                    for (const char* const* p = filelist; *p != nullptr; ++p) {
                        chosen.emplace_back(*p);
                    }
                    gui->setFilePaths(chosen);
                    gui->startParsing(chosen);
                },
                this,
                nullptr,
                filters,
                2,
                nullptr,
                true);
        }
    } else {
        if (ImGui::Button("Cancel")) {
            cancelParsing();
        }
    }

    ImGui::SameLine();
    ImGui::Text("Files: %zu / %zu | Kills: %zu | Hits: %zu",
                _filesDone,
                _filesTotal,
                _allEvents.size(),
                _allDamageEvents.size());

    ImGui::Separator();

    if (ImGui::BeginTabBar("MainTabs")) {
        if (ImGui::BeginTabItem("Kills & Exp")) {
            renderKillsTab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("DPS")) {
            renderDpsTab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::End();
}

void AppGui::renderKillsTab() {
    bool needsRebuild = false;

    needsRebuild |= ImGui::Checkbox("Time filter", &_useTimeFilter);

    if (_useTimeFilter) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(160.0f);
        int fromVals[4] = {_fromMonth, _fromDay, _fromHour, _fromMin};
        if (ImGui::InputInt4("From (M/D H:M)", fromVals)) {
            _fromMonth = fromVals[0];
            _fromDay = fromVals[1];
            _fromHour = fromVals[2];
            _fromMin = fromVals[3];
            needsRebuild = true;
        }

        ImGui::SameLine();
        ImGui::SetNextItemWidth(160.0f);
        int toVals[4] = {_toMonth, _toDay, _toHour, _toMin};
        if (ImGui::InputInt4("Until (M/D H:M)", toVals)) {
            _toMonth = toVals[0];
            _toDay = toVals[1];
            _toHour = toVals[2];
            _toMin = toVals[3];
            needsRebuild = true;
        }
    }

    ImGui::SameLine();
    ImGui::Text("Total kills: %zu | Total exp: %llu",
                _totalKills,
                static_cast<unsigned long long>(_totalExp));

    if (needsRebuild) {
        rebuildStats();
    }

    ImGui::Separator();

    ImGuiTableFlags tableFlags =
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
        ImGuiTableFlags_Sortable;

    if (ImGui::BeginTable("MobStatsTable", 4, tableFlags)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Monster Name",
                                ImGuiTableColumnFlags_WidthStretch,
                                0.0f,
                                static_cast<ImGuiID>(GuiSortColumn::MobName));
        ImGui::TableSetupColumn("Kills",
                                ImGuiTableColumnFlags_WidthFixed |
                                    ImGuiTableColumnFlags_DefaultSort |
                                    ImGuiTableColumnFlags_PreferSortDescending,
                                100.0f,
                                static_cast<ImGuiID>(GuiSortColumn::Kills));
        ImGui::TableSetupColumn("Total experience",
                                ImGuiTableColumnFlags_WidthFixed,
                                150.0f,
                                static_cast<ImGuiID>(GuiSortColumn::TotalExp));
        ImGui::TableSetupColumn("Exp / mob",
                                ImGuiTableColumnFlags_WidthFixed,
                                120.0f,
                                static_cast<ImGuiID>(GuiSortColumn::AvgExp));
        ImGui::TableHeadersRow();

        if (ImGuiTableSortSpecs* sortSpecs = ImGui::TableGetSortSpecs()) {
            if (sortSpecs->SpecsCount > 0) {
                const ImGuiTableColumnSortSpecs& spec = sortSpecs->Specs[0];
                const auto nextColumn =
                    static_cast<GuiSortColumn>(spec.ColumnUserID);
                const bool nextAscending =
                    (spec.SortDirection == ImGuiSortDirection_Ascending);

                if (nextColumn != _sortColumn ||
                    nextAscending != _sortAscending || sortSpecs->SpecsDirty) {
                    _sortColumn = nextColumn;
                    _sortAscending = nextAscending;
                    sortMobStats();
                    sortSpecs->SpecsDirty = false;
                }
            }
        }

        for (const auto& m : _mobStats) {
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(m.mobName.c_str());

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%zu", m.totalKills);

            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%llu", static_cast<unsigned long long>(m.totalExp));

            ImGui::TableSetColumnIndex(3);
            if (m.totalKills > 0 && m.totalExp > 0 &&
                m.totalExp < m.totalKills) {
                ImGui::TextUnformatted("< 1");
            } else {
                const std::uint64_t avgExp =
                    m.totalKills > 0 ? (m.totalExp / m.totalKills) : 0;
                ImGui::Text("%llu", static_cast<unsigned long long>(avgExp));
            }
        }

        ImGui::EndTable();
    }
}

void AppGui::renderDpsTab() {
    if (ImGui::Checkbox("Today", &_dpsTodayOnly)) {
        _selectedDpsTargetIdx = 0;
        _selectedDpsFightIdx = 0;
    }

    ImGui::SameLine();
    ImGui::Text("Targets: %zu", _dpsTargets.size());
    ImGui::Separator();

    std::vector<std::size_t> visibleTargetIndices;
    visibleTargetIndices.reserve(_dpsTargets.size());
    for (std::size_t i = 0; i < _dpsTargets.size(); ++i) {
        const bool hasFight =
            std::any_of(_dpsTargets[i].fights.begin(),
                        _dpsTargets[i].fights.end(),
                        [this](const DpsFightSummary& f) {
                            return !_dpsTodayOnly || f.isToday;
                        });
        if (hasFight) {
            visibleTargetIndices.push_back(i);
        }
    }

    if (visibleTargetIndices.empty()) {
        ImGui::TextUnformatted(
            _dpsTodayOnly ? "No damage events found for today."
                          : "No damage events with damage > 0 loaded.");
        return;
    }

    if (_selectedDpsTargetIdx >= _dpsTargets.size() ||
        std::find(visibleTargetIndices.begin(),
                  visibleTargetIndices.end(),
                  _selectedDpsTargetIdx) == visibleTargetIndices.end()) {
        _selectedDpsTargetIdx = visibleTargetIndices.front();
        _selectedDpsFightIdx = 0;
    }

    const float availHeight = ImGui::GetContentRegionAvail().y;

    // targets
    ImGui::BeginChild("DpsTargetsPane", ImVec2(280.0f, availHeight), true);
    ImGui::TextUnformatted("Targets");
    ImGui::Separator();
    for (std::size_t idx : visibleTargetIndices) {
        const auto& group = _dpsTargets[idx];
        const std::size_t fightCount =
            collectVisibleFights(group, _dpsTodayOnly).size();
        const bool selected = (idx == _selectedDpsTargetIdx);
        char itemLabel[256]{};
        std::snprintf(itemLabel,
                      sizeof(itemLabel),
                      "%s (%zu)##target_%zu",
                      group.targetName.c_str(),
                      fightCount,
                      idx);
        if (ImGui::Selectable(itemLabel, selected)) {
            _selectedDpsTargetIdx = idx;
            _selectedDpsFightIdx = 0;
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // selected target fights
    const auto& curGroup = _dpsTargets[_selectedDpsTargetIdx];
    const auto curFights = collectVisibleFights(curGroup, _dpsTodayOnly);

    if (_selectedDpsFightIdx >= curFights.size()) {
        _selectedDpsFightIdx = 0;
    }

    ImGui::BeginChild("DpsFightsPane", ImVec2(260.0f, availHeight), true);
    ImGui::Text("Fights: %s", curGroup.targetName.c_str());
    ImGui::Separator();
    for (std::size_t fIdx = 0; fIdx < curFights.size(); ++fIdx) {
        const auto& f = curFights[fIdx];
        const bool selected = (fIdx == _selectedDpsFightIdx);
        char fightRow[128]{};
        std::snprintf(fightRow,
                      sizeof(fightRow),
                      "%s (%llu DPS)##fight_%zu",
                      f.timeLabel.c_str(),
                      static_cast<unsigned long long>(f.dps),
                      fIdx);
        if (ImGui::Selectable(fightRow, selected)) {
            _selectedDpsFightIdx = fIdx;
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // selected fight metrics
    ImGui::BeginChild("DpsMetricsPane", ImVec2(0.0f, availHeight), true);
    if (!curFights.empty() && _selectedDpsFightIdx < curFights.size()) {
        const auto& fight = curFights[_selectedDpsFightIdx];
        ImGui::Text("Target: %s", curGroup.targetName.c_str());
        ImGui::Text("Start time: %s", fight.timeLabel.c_str());
        ImGui::Separator();

        if (ImGui::BeginTable(
                "FightMetricsTable",
                2,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn(
                "Metric", ImGuiTableColumnFlags_WidthFixed, 180.0f);
            ImGui::TableSetupColumn("Value",
                                    ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted("Total damage");
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%llu",
                        static_cast<unsigned long long>(fight.totalDamage));

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted("DPS");
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%llu", static_cast<unsigned long long>(fight.dps));

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted("Duration (sec)");
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%u", static_cast<unsigned>(fight.durationSec));

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted("Max hit");
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%llu", static_cast<unsigned long long>(fight.maxHit));

            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
}

AppGui::AppGui(std::vector<std::filesystem::path> initialPaths) :
        _filePaths(std::move(initialPaths)) {
    if (!_filePaths.empty()) {
        const auto str = _filePaths.front().string();
        std::snprintf(_pathInputBuf, sizeof(_pathInputBuf), "%s", str.c_str());
    }
}

AppGui::~AppGui() {
    cancelParsing();
    if (_workerThread.joinable()) {
        _workerThread.join();
    }
}

void AppGui::setFilePaths(const std::vector<std::filesystem::path>& paths) {
    _filePaths = paths;
    if (!_filePaths.empty()) {
        const auto str = _filePaths.front().string();
        std::snprintf(_pathInputBuf, sizeof(_pathInputBuf), "%s", str.c_str());
    } else {
        _pathInputBuf[0] = '\0';
    }
}

void AppGui::cancelParsing() { _cancelRequested.store(true); }

void AppGui::startParsing(const std::vector<fs::path>& paths) {
    cancelParsing();
    if (_workerThread.joinable()) {
        _workerThread.join();
    }

    {
        std::lock_guard lock(_queMut);
        std::queue<ParsedBatch> empty;
        std::swap(_batchQueue, empty);
    }

    _allEvents.clear();
    _allDamageEvents.clear();
    _mobStats.clear();
    _dpsTargets.clear();
    _selectedDpsTargetIdx = 0;
    _selectedDpsFightIdx = 0;
    _totalKills = 0;
    _totalExp = 0;
    _filesDone = 0;
    _filesTotal = paths.size();
    _cancelRequested.store(false);
    _isParsing.store(true);

    _workerThread = std::thread([this, paths]() {
        parseLogFileStreamFull(
            paths,
            [this](std::size_t idx,
                   std::size_t total,
                   const std::filesystem::path& p,
                   std::vector<KillEvent>&& killEvents,
                   std::vector<DamageEvent>&& damageEvents) {
                ParsedBatch batch{idx,
                                  total,
                                  p,
                                  std::move(killEvents),
                                  std::move(damageEvents)};
                std::lock_guard lock(_queMut);
                _batchQueue.push(std::move(batch));
            },
            &_cancelRequested);
        _isParsing.store(false);
    });
}

void AppGui::pollWorkerBatches() {
    std::queue<ParsedBatch> localQueue;
    {
        std::lock_guard lock(_queMut);
        std::swap(localQueue, _batchQueue);
    }

    bool anyAdded = false;
    while (!localQueue.empty()) {
        ParsedBatch batch = std::move(localQueue.front());
        localQueue.pop();

        _filesDone = batch.fileIndex + 1;
        _filesTotal = batch.totalFiles;

        if (!batch.events.empty()) {
            _allEvents.insert(_allEvents.end(),
                              std::make_move_iterator(batch.events.begin()),
                              std::make_move_iterator(batch.events.end()));
            anyAdded = true;
        }
        if (!batch.damageEvents.empty()) {
            _allDamageEvents.insert(
                _allDamageEvents.end(),
                std::make_move_iterator(batch.damageEvents.begin()),
                std::make_move_iterator(batch.damageEvents.end()));
            anyAdded = true;
        }
    }

    if (anyAdded) {
        rebuildStats();
        rebuildDpsStats();
    }
}

void AppGui::rebuildStats() {
    _mobStats.clear();
    _totalKills = 0;
    _totalExp = 0;

    const int fromKey =
        ((_fromMonth * 31 + _fromDay) * 24 + _fromHour) * 60 + _fromMin;
    const int toKey = ((_toMonth * 31 + _toDay) * 24 + _toHour) * 60 + _toMin;

    for (const auto& ev : _allEvents) {
        if (_useTimeFilter) {
            const int evKey =
                ((ev.timestamp.month * 31 + ev.timestamp.day) * 24 +
                 ev.timestamp.hour) *
                    60 +
                ev.timestamp.minute;
            if (evKey < fromKey || evKey > toKey) {
                continue;
            }
        }

        auto it = std::find_if(
            _mobStats.begin(), _mobStats.end(), [&](const MobStats& s) {
                return s.mobName == ev.mobName;
            });
        if (it == _mobStats.end()) {
            _mobStats.push_back(MobStats{ev.mobName, 1, ev.exp});
        } else {
            it->totalKills += 1;
            it->totalExp += ev.exp;
        }
        _totalKills += 1;
        _totalExp += ev.exp;
    }

    sortMobStats();
}

void AppGui::rebuildDpsStats() {
    std::map<std::string, std::vector<DamageEvent>> byTarget;
    for (const auto& ev : _allDamageEvents) {
        if (ev.damage == 0 || ev.targetName.empty()) {
            continue;
        }
        byTarget[ev.targetName].push_back(ev);
    }

    std::vector<DpsTargetGroup> groups;
    groups.reserve(byTarget.size());

    for (auto& [targetName, hits] : byTarget) {
        std::stable_sort(hits.begin(),
                         hits.end(),
                         [](const DamageEvent& a, const DamageEvent& b) {
                             return a.timestamp < b.timestamp;
                         });

        DpsTargetGroup group;
        group.targetName = targetName;

        std::vector<DamageEvent> currentFight;
        std::int64_t prevSec = 0;

        for (const auto& h : hits) {
            const std::int64_t hSec = timestampToEpochSeconds(h.timestamp);
            if (currentFight.empty()) {
                currentFight.push_back(h);
                prevSec = hSec;
            } else if ((hSec - prevSec) > kFightGapSeconds) {
                group.fights.push_back(buildFightSummary(currentFight));
                currentFight.clear();
                currentFight.push_back(h);
                prevSec = hSec;
            } else {
                currentFight.push_back(h);
                prevSec = hSec;
            }
        }

        if (!currentFight.empty()) {
            group.fights.push_back(buildFightSummary(currentFight));
        }

        if (!group.fights.empty()) {
            groups.push_back(std::move(group));
        }
    }

    _dpsTargets = std::move(groups);
}

void AppGui::sortMobStats() {
    if (_mobStats.size() < 2) {
        return;
    }

    std::sort(
        _mobStats.begin(),
        _mobStats.end(),
        [this](const MobStats& a, const MobStats& b) -> bool {
            auto compareField = [&](const auto& valA, const auto& valB) -> int {
                if (valA == valB) {
                    return 0;
                }
                const bool isLess = valA < valB;
                if (_sortAscending) {
                    return isLess ? -1 : 1;
                }
                return isLess ? 1 : -1;
            };

            int order = 0;
            switch (_sortColumn) {
                case GuiSortColumn::MobName:
                    order = compareField(a.mobName, b.mobName);
                    if (order == 0) {
                        order = compareField(a.totalKills, b.totalKills);
                    }
                    break;
                case GuiSortColumn::Kills:
                    order = compareField(a.totalKills, b.totalKills);
                    if (order == 0) {
                        order = compareField(a.totalExp, b.totalExp);
                    }
                    break;
                case GuiSortColumn::TotalExp:
                    order = compareField(a.totalExp, b.totalExp);
                    if (order == 0) {
                        order = compareField(a.totalKills, b.totalKills);
                    }
                    break;
                case GuiSortColumn::AvgExp: {
                    const std::uint64_t avgA =
                        a.totalKills > 0 ? (a.totalExp / a.totalKills) : 0;
                    const std::uint64_t avgB =
                        b.totalKills > 0 ? (b.totalExp / b.totalKills) : 0;
                    order = compareField(avgA, avgB);
                    if (order == 0) {
                        order = compareField(a.totalExp, b.totalExp);
                    }
                    break;
                }
            }

            if (order != 0) {
                return order < 0;
            }
            return a.mobName < b.mobName;
        });
}