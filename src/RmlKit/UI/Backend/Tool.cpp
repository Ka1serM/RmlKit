#include "RmlKit/UI/Backend/Tool.h"

#include <algorithm>
#include <cstdint>

namespace RmlKit::UI {

namespace {

std::string base64(std::span<const std::byte> bytes) {
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string text;
    text.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t index = 0; index < bytes.size(); index += 3) {
        const std::size_t count = std::min<std::size_t>(3, bytes.size() - index);
        std::uint32_t group = 0;
        for (std::size_t part = 0; part < 3; ++part)
            group = group << 8 | (part < count ? std::to_integer<std::uint32_t>(bytes[index + part]) : 0);
        for (std::size_t part = 0; part < 4; ++part)
            text += part <= count ? alphabet[group >> (18 - 6 * part) & 63] : '=';
    }
    return text;
}

}

nlohmann::json toolText(const std::string_view text) {
    return {{"content", {{{"type", "text"}, {"text", text}}}}};
}

nlohmann::json toolError(const std::string_view message) {
    nlohmann::json result = toolText(message);
    result["isError"] = true;
    return result;
}

nlohmann::json toolImage(const std::span<const std::byte> png) {
    return {{"content", {{{"type", "image"}, {"mimeType", "image/png"}, {"data", base64(png)}}}}};
}

}
