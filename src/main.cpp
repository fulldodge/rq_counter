#include "parser.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <print>
#include <queue>
#include <thread>

namespace fs = std::filesystem;

struct ParsedBatch {
    std::size_t fileIndex{0};
    std::size_t totalFiles{0};
    fs::path filePath;
    std::vector<KillEvent> events;
};

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::println(stderr, "Usage: {} <file1> [file2] ...", argv[0]);
        return 1;
    }
    std::vector<fs::path> paths;

    paths.reserve(static_cast<size_t>(argc - 1));
    for (int i = 1; i < argc; ++i) {
        paths.emplace_back(argv[i]);
    }

    std::mutex queMut;
    std::condition_variable queCv;
    std::queue<ParsedBatch> readyBatches;

    bool isWorkerDone{false};
    std::atomic<bool> cancelRequested{false};

    std::thread worker([&]() {
        parseLogFileStream(
            paths,
            [&](std::size_t idx,
                std::size_t total,
                const fs::path& p,
                std::vector<KillEvent>&& fileEvents) {
                {
                    std::lock_guard lock(queMut);
                    readyBatches.push(
                        ParsedBatch{idx, total, p, std::move(fileEvents)});
                }
                queCv.notify_one();
            },
            &cancelRequested);

        {
            std::lock_guard lock(queMut);
            isWorkerDone = true;
        }
        queCv.notify_one();
    });

    std::size_t totalKills = 0;

    while (true) {
        std::unique_lock lock(queMut);

        queCv.wait(lock,
                   [&]() { return !readyBatches.empty() || isWorkerDone; });

        while (!readyBatches.empty()) {
            ParsedBatch batch = std::move(readyBatches.front());
            readyBatches.pop();
            lock.unlock();

            totalKills += batch.events.size();
            std::println("[{}/{}] {}: +{} events (total: {})",
                         batch.fileIndex + 1,
                         batch.totalFiles,
                         batch.filePath.filename().string(),
                         batch.events.size(),
                         totalKills);
            lock.lock();
        }
        if (isWorkerDone) {
            break;
        }
    }
    worker.join();
    std::println("Done. Total kills: {}", totalKills);
    return 0;
}