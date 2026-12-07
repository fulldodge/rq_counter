#include "SDL3/SDL_dialog.h"
#include "gui.hpp"
#include "imgui.h"

#include <cstdio>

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
    ImGui::Text("Files: %zu / %zu | Events: %zu",
                _filesDone,
                _filesTotal,
                _allEvents.size());

    ImGui::Separator();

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
        ImGui::TableSetupColumn("Monster",
                                ImGuiTableColumnFlags_WidthStretch,
                                0.0f,
                                static_cast<ImGuiID>(GuiSortColumn::MobName));
        ImGui::TableSetupColumn("Kills",
                                ImGuiTableColumnFlags_WidthFixed |
                                    ImGuiTableColumnFlags_DefaultSort,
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
                    nextAscending != _sortAscending) {
                    _sortColumn = nextColumn;
                    _sortAscending = nextAscending;
                    sortMobStats();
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
            const std::uint64_t avgExp =
                m.totalKills > 0 ? (m.totalExp / m.totalKills) : 0;
            ImGui::Text("%llu", static_cast<unsigned long long>(avgExp));
        }

        ImGui::EndTable();
    }

    ImGui::End();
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

void AppGui::startParsing(const std::vector<std::filesystem::path>& paths) {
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
    _mobStats.clear();
    _totalKills = 0;
    _totalExp = 0;
    _filesDone = 0;
    _filesTotal = paths.size();
    _cancelRequested.store(false);
    _isParsing.store(true);

    _workerThread = std::thread([this, paths]() {
        parseLogFileStream(
            paths,
            [this](std::size_t idx,
                   std::size_t total,
                   const std::filesystem::path& p,
                   std::vector<KillEvent>&& events) {
                ParsedBatch batch{idx, total, p, std::move(events)};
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
    }

    if (anyAdded) {
        rebuildStats();
    }
}

void AppGui::rebuildStats() {
    std::vector<KillEvent> filtered;
    filtered.reserve(_allEvents.size());

    for (const auto& ev : _allEvents) {
        if (_useTimeFilter) {
            // Сравниваем по (месяц, день, час, минута) без жёсткой привязки к
            // году 2026
            const int evKey =
                ((ev.timestamp.month * 31 + ev.timestamp.day) * 24 +
                 ev.timestamp.hour) *
                    60 +
                ev.timestamp.minute;
            const int fromKey =
                ((_fromMonth * 31 + _fromDay) * 24 + _fromHour) * 60 + _fromMin;
            const int toKey =
                ((_toMonth * 31 + _toDay) * 24 + _toHour) * 60 + _toMin;
            if (evKey < fromKey || evKey > toKey) {
                continue;
            }
        }
        filtered.push_back(ev);
    }

    // Агрегация по мобам (если в analytics.hpp уже есть функция агрегации —
    // можно вызвать её)
    _mobStats.clear();
    _totalKills = 0;
    _totalExp = 0;

    for (const auto& ev : filtered) {
        auto it = std::find_if(
            _mobStats.begin(), _mobStats.end(), [&](const MobStats& s) {
                return s.mobName == ev.mobName;
            });
        if (it == _mobStats.end()) {
            _mobStats.push_back(
                MobStats{ev.mobName, 1, static_cast<std::uint64_t>(ev.exp)});
        } else {
            it->totalKills += 1;
            it->totalExp += static_cast<std::uint64_t>(ev.exp);
        }
        _totalKills += 1;
        _totalExp += static_cast<std::uint64_t>(ev.exp);
    }

    sortMobStats();
}

void AppGui::sortMobStats() {
    if (_mobStats.size() < 2) {
        return;
    }

    std::sort(
        _mobStats.begin(),
        _mobStats.end(),
        [this](const MobStats& a, const MobStats& b) -> bool {
            auto lessBy = [&](auto valA, auto valB) -> bool {
                if (valA == valB) {
                    return false;
                }
                return _sortAscending ? (valA < valB) : (valA > valB);
            };

            bool cmp = false;
            switch (_sortColumn) {
                case GuiSortColumn::MobName:
                    cmp = lessBy(a.mobName, b.mobName);
                    break;
                case GuiSortColumn::Kills:
                    cmp = lessBy(a.totalKills, b.totalKills);
                    break;
                case GuiSortColumn::TotalExp:
                    cmp = lessBy(a.totalExp, b.totalExp);
                    break;
                case GuiSortColumn::AvgExp: {
                    const std::uint64_t avgA =
                        a.totalKills > 0 ? (a.totalExp / a.totalKills) : 0;
                    const std::uint64_t avgB =
                        b.totalKills > 0 ? (b.totalExp / b.totalKills) : 0;
                    cmp = lessBy(avgA, avgB);
                    break;
                }
            }

            if (cmp) {
                return true;
            }

            switch (_sortColumn) {
                case GuiSortColumn::MobName:
                    if (a.mobName != b.mobName)
                        return false;
                    return a.totalExp < b.totalExp;
                case GuiSortColumn::Kills:
                    if (a.totalKills != b.totalKills)
                        return false;
                    return a.mobName < b.mobName;
                case GuiSortColumn::TotalExp:
                    if (a.totalExp != b.totalExp)
                        return false;
                    return a.mobName < b.mobName;
                case GuiSortColumn::AvgExp: {
                    const std::uint64_t avgA =
                        a.totalKills > 0 ? (a.totalExp / a.totalKills) : 0;
                    const std::uint64_t avgB =
                        b.totalKills > 0 ? (b.totalExp / b.totalKills) : 0;
                    if (avgA != avgB)
                        return false;
                    return a.mobName < b.mobName;
                }
            }
            return false;
        });
}