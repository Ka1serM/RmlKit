#include "RmlKit/UI/Backend/FrameStats.h"

#include <algorithm>
#include <format>

#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/StringUtilities.h>
#include <SDL3/SDL_timer.h>

#include "RmlKit/UI/Backend/Fatal.h"

namespace RmlKit::UI {

namespace {

constexpr Uint64 averagedNs = SDL_NS_PER_SECOND / 2;
constexpr double writeSeconds = 0.5;

constexpr const char* panel = R"(<rml>
<head>
<style>
body#rmlkit-frame-stats {
    position: absolute;
    top: 44dp;
    right: 12dp;
    left: auto;
    bottom: auto;
    width: auto;
    height: auto;
    margin: 0;
    padding: 10dp 12dp;
    display: block;
    border-radius: 8dp;
    background-color: #000000d0;
    color: #f5f5f5;
    font-family: "JetBrains Mono";
    font-size: 12dp;
    line-height: 17dp;
    pointer-events: none;
}

#rmlkit-frame-stats p {
    margin: 0;
    color: #f5f5f5;
    white-space: pre;
}
</style>
</head>
<body id="rmlkit-frame-stats"><p id="text"></p></body>
</rml>)";

struct Spread {
    double average = 0.0;
    double max = 0.0;
};

template <class Read>
Spread spread(const std::deque<FrameSample>& samples, const Read read) {
    Spread result;
    for (const FrameSample& sample : samples) {
        const double value = read(sample);
        result.average += value;
        result.max = std::max(result.max, value);
    }
    result.average /= static_cast<double>(samples.size());
    return result;
}

}

FrameStats::FrameStats(Window& window) : context(window.openContext(std::format("rmlkit-frame-stats-{}", window.getId()), textInput)) {
    Rml::ElementDocument* document = context->LoadDocumentFromMemory(panel, "rmlkit-frame-stats");
    if (!document)
        fatal("RmlUi cannot load the frame statistics");
    text = document->GetElementById("text");
    document->Show();
}

void FrameStats::add(const FrameSample& sample) {
    samples.push_back(sample);
    while (sample.start - samples.front().start > averagedNs)
        samples.pop_front();
}

void FrameStats::prepare(const Rml::Vector2i size) {
    context->SetDimensions(size);
    const Uint64 now = SDL_GetTicksNS();
    if (now - written >= static_cast<Uint64>(writeSeconds * SDL_NS_PER_SECOND)) {
        written = now;
        write();
    }
    //! The panel asks for a frame twice a second, so its numbers also settle when the window is idle.
    context->RequestNextUpdate(writeSeconds);
    context->Update();
}

void FrameStats::write() {
    if (samples.empty()) {
        text->SetInnerRML("No frame yet");
        return;
    }
    const FrameSample& last = samples.back();
    const double seconds = static_cast<double>(last.start - samples.front().start) / SDL_NS_PER_SECOND;
    const double rate = seconds > 0.0 ? static_cast<double>(samples.size() - 1) / seconds : 0.0;
    const Spread update = spread(samples, [](const FrameSample& sample) { return sample.update; });
    const Spread record = spread(samples, [](const FrameSample& sample) { return sample.timing.record; });
    const Spread acquire = spread(samples, [](const FrameSample& sample) { return sample.timing.acquire; });
    const Spread submit = spread(samples, [](const FrameSample& sample) { return sample.timing.submit + sample.timing.present; });
    const Spread wait = spread(samples, [](const FrameSample& sample) { return sample.timing.wait; });
    const Spread cpu = spread(samples, [](const FrameSample& sample) {
        return sample.update + sample.timing.acquire + sample.timing.record + sample.timing.submit + sample.timing.present;
    });
    const Spread gpu = spread(samples, [](const FrameSample& sample) { return sample.gpu; });
    const Spread draws = spread(samples, [](const FrameSample& sample) { return static_cast<double>(sample.counts.draws); });
    const Spread passes = spread(samples, [](const FrameSample& sample) { return static_cast<double>(sample.counts.passes); });
    const Spread layers = spread(samples, [](const FrameSample& sample) { return static_cast<double>(sample.counts.layers); });
    std::size_t geometryUploads = 0;
    std::size_t uploadedBytes = 0;
    std::size_t textureUploads = 0;
    std::size_t targetRebuilds = 0;
    for (const FrameSample& sample : samples) {
        geometryUploads += sample.counts.geometryUploads;
        uploadedBytes += sample.counts.uploadedBytes;
        textureUploads += sample.counts.textureUploads;
        targetRebuilds += sample.counts.targetRebuilds;
    }
    const auto line = [](const char* name, const Spread& value, const char* note) { return std::format("{:<9}{:>7.2f}{:>8.2f}   {}\n", name, value.average, value.max, note); };
    Rml::String lines = std::format("{:<9}{:>7.1f}   {} frames in {:.1f} s\n", "frames/s", rate, samples.size(), seconds);
    lines += std::format("{:<9}{:>7}{:>8}   ms\n", "", "mean", "max");
    lines += line("cpu", cpu, "the frame on the CPU");
    lines += line(" update", update, "data, styles, layout");
    lines += line(" record", record, "RmlUi draw, commands");
    lines += line(" acquire", acquire, "image, swapchain rebuild");
    lines += line(" submit", submit, "submit, present");
    lines += line("wait", wait, "vsync, frames in flight");
    lines += line("gpu", gpu, "timestamps");
    lines += std::format("\ndraws {:.0f}  passes {:.0f}  layers {:.0f} per frame\n", draws.average, passes.average, layers.average);
    lines += std::format("geometry {} uploads, {} KB; {} live\n", geometryUploads, uploadedBytes / 1024, last.counts.liveGeometries);
    lines += std::format("textures {} uploads; {} live\n", textureUploads, last.counts.liveTextures);
    lines += std::format("targets  {} x {}, {} rebuilds\n", last.size.x, last.size.y, targetRebuilds);
    lines += std::format("over the last {:.1f} s", static_cast<double>(averagedNs) / SDL_NS_PER_SECOND);
    text->SetInnerRML(Rml::StringUtilities::EncodeRml(lines));
}

}
