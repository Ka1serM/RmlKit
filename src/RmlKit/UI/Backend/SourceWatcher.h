#pragma once

#include <condition_variable>
#include <filesystem>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>
#include <vector>

namespace RmlKit::UI {

class SourceWatcher {
public:
    SourceWatcher(std::vector<std::filesystem::path> folders, std::function<void()> changed);
    ~SourceWatcher();
    SourceWatcher(const SourceWatcher&) = delete;
    SourceWatcher& operator=(const SourceWatcher&) = delete;

private:
    void watch(std::stop_token stop);
    std::filesystem::file_time_type newest() const;

    std::vector<std::filesystem::path> folders;
    std::function<void()> changed;
    std::mutex mutex;
    std::condition_variable_any wake;
    std::jthread thread;
};

}
