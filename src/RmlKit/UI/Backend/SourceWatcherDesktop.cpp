#include "RmlKit/UI/Backend/SourceWatcher.h"

#include <algorithm>
#include <chrono>
#include <system_error>

#include "RmlKit/UI/Backend/Dispatcher.h"

namespace RmlKit::UI {

namespace {
constexpr std::chrono::milliseconds pollInterval{250};
}

SourceWatcher::SourceWatcher(std::vector<std::filesystem::path> folders, std::function<void()> changed)
    : folders(std::move(folders)), changed(std::move(changed)), thread([this](const std::stop_token stop) { watch(stop); }) {}

SourceWatcher::~SourceWatcher() {
    thread.request_stop();
    wake.notify_all();
}

void SourceWatcher::watch(const std::stop_token stop) {
    std::filesystem::file_time_type seen = newest();
    std::unique_lock lock(mutex);
    while (!wake.wait_for(lock, stop, pollInterval, [] { return false; })) {
        if (stop.stop_requested())
            return;
        const std::filesystem::file_time_type latest = newest();
        if (latest == seen)
            continue;
        seen = latest;
        Dispatcher::postUi([this] { changed(); });
    }
}

std::filesystem::file_time_type SourceWatcher::newest() const {
    std::filesystem::file_time_type latest{};
    for (const std::filesystem::path& folder : folders) {
        std::error_code error;
        for (std::filesystem::recursive_directory_iterator entry(folder, error), end; !error && entry != end; entry.increment(error))
            latest = std::max(latest, entry->last_write_time(error));
    }
    return latest;
}

}
