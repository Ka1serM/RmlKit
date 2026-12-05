#include "RmlKit/Rpc/Password.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <optional>
#include <vector>

#include <monocypher.h>

#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
#else
#include <sys/random.h>
#endif

namespace RmlKit::Rpc {

namespace {
//! The OWASP minimum for Argon2id: 19 MiB of memory, 2 passes and 1 lane.
constexpr std::uint32_t memoryBlocks = 19456;
constexpr std::uint32_t passes = 2;
constexpr std::uint32_t lanes = 1;
//! A stored hash cannot ask for more than 1 GiB.
constexpr std::uint32_t maxMemoryBlocks = 1024 * 1024;
constexpr std::size_t saltSize = 16;
constexpr std::size_t hashSize = 32;
constexpr std::string_view base64Digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void randomBytes(std::uint8_t* bytes, const std::size_t size) {
#if defined(_WIN32)
    if (BCryptGenRandom(nullptr, bytes, static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0)
        return;
#else
    std::size_t filled = 0;
    while (filled < size) {
        const ssize_t got = getrandom(bytes + filled, size - filled, 0);
        if (got <= 0)
            break;
        filled += static_cast<std::size_t>(got);
    }
    if (filled == size)
        return;
#endif
    std::fputs("The system gives no random bytes, so the server cannot make salts and tokens.\n", stderr);
    std::abort();
}

std::string hex(const std::uint8_t* bytes, const std::size_t size) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string text;
    text.reserve(size * 2);
    for (std::size_t index = 0; index < size; ++index) {
        text += digits[bytes[index] >> 4];
        text += digits[bytes[index] & 0xF];
    }
    return text;
}

//! PHC strings use base64 without padding.
std::string base64(const std::uint8_t* bytes, const std::size_t size) {
    std::string text;
    std::uint32_t buffer = 0;
    int bits = 0;
    for (std::size_t index = 0; index < size; ++index) {
        buffer = (buffer << 8) | bytes[index];
        bits += 8;
        while (bits >= 6) {
            bits -= 6;
            text += base64Digits[(buffer >> bits) & 0x3F];
        }
    }
    if (bits > 0)
        text += base64Digits[(buffer << (6 - bits)) & 0x3F];
    return text;
}

std::optional<std::vector<std::uint8_t>> unbase64(const std::string_view text) {
    std::vector<std::uint8_t> bytes;
    std::uint32_t buffer = 0;
    int bits = 0;
    for (const char digit : text) {
        const std::size_t value = base64Digits.find(digit);
        if (value == std::string_view::npos)
            return std::nullopt;
        buffer = (buffer << 6) | static_cast<std::uint32_t>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<std::uint8_t>((buffer >> bits) & 0xFF));
        }
    }
    return bytes;
}

void argon2(std::uint8_t* hash, const std::uint32_t blocks, const std::uint32_t passCount, const std::string_view password,
            const std::vector<std::uint8_t>& salt) {
    std::vector<std::uint64_t> workArea(static_cast<std::size_t>(blocks) * 128);
    const crypto_argon2_config config{.algorithm = CRYPTO_ARGON2_ID, .nb_blocks = blocks, .nb_passes = passCount, .nb_lanes = lanes};
    const crypto_argon2_inputs inputs{.pass = reinterpret_cast<const std::uint8_t*>(password.data()),
                                      .salt = salt.data(),
                                      .pass_size = static_cast<std::uint32_t>(password.size()),
                                      .salt_size = static_cast<std::uint32_t>(salt.size())};
    crypto_argon2(hash, hashSize, workArea.data(), config, inputs, crypto_argon2_no_extras);
    crypto_wipe(workArea.data(), workArea.size() * sizeof(std::uint64_t));
}

//! Reads "name=number" at the start of the text and moves past it.
std::optional<std::uint32_t> readParameter(std::string_view& text, const std::string_view name) {
    if (!text.starts_with(name) || text.size() <= name.size() || text[name.size()] != '=')
        return std::nullopt;
    text.remove_prefix(name.size() + 1);
    std::uint32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc())
        return std::nullopt;
    text.remove_prefix(static_cast<std::size_t>(end - text.data()));
    if (text.starts_with(','))
        text.remove_prefix(1);
    return value;
}

std::optional<std::string_view> nextField(std::string_view& text) {
    if (!text.starts_with('$'))
        return std::nullopt;
    text.remove_prefix(1);
    const std::size_t end = text.find('$');
    const std::string_view field = text.substr(0, end);
    text.remove_prefix(end == std::string_view::npos ? text.size() : end);
    return field;
}
}

std::string hashPassword(const std::string_view password) {
    std::vector<std::uint8_t> salt(saltSize);
    randomBytes(salt.data(), salt.size());
    std::array<std::uint8_t, hashSize> hash{};
    argon2(hash.data(), memoryBlocks, passes, password, salt);
    return std::format("$argon2id$v=19$m={},t={},p={}${}${}", memoryBlocks, passes, lanes, base64(salt.data(), salt.size()), base64(hash.data(), hash.size()));
}

bool checkPassword(const std::string_view password, const std::string_view stored) {
    std::string_view text = stored;
    const std::optional<std::string_view> algorithm = nextField(text);
    const std::optional<std::string_view> version = nextField(text);
    std::optional<std::string_view> parameters = nextField(text);
    const std::optional<std::string_view> saltText = nextField(text);
    const std::optional<std::string_view> hashText = nextField(text);
    if (!algorithm || *algorithm != "argon2id" || !version || *version != "v=19" || !parameters || !saltText || !hashText || !text.empty())
        return false;
    const std::optional<std::uint32_t> blocks = readParameter(*parameters, "m");
    const std::optional<std::uint32_t> passCount = readParameter(*parameters, "t");
    const std::optional<std::uint32_t> laneCount = readParameter(*parameters, "p");
    if (!blocks || !passCount || !laneCount || !parameters->empty() || *laneCount != lanes || *blocks < 8 || *blocks > maxMemoryBlocks || *passCount < 1)
        return false;
    const std::optional<std::vector<std::uint8_t>> salt = unbase64(*saltText);
    const std::optional<std::vector<std::uint8_t>> expected = unbase64(*hashText);
    if (!salt || salt->size() < 8 || !expected || expected->size() != hashSize)
        return false;
    std::array<std::uint8_t, hashSize> hash{};
    argon2(hash.data(), *blocks, *passCount, password, *salt);
    return crypto_verify32(hash.data(), expected->data()) == 0;
}

std::string newToken() {
    std::array<std::uint8_t, 32> bytes{};
    randomBytes(bytes.data(), bytes.size());
    return hex(bytes.data(), bytes.size());
}

std::string tokenKey(const std::string_view token) {
    std::array<std::uint8_t, 32> hash{};
    crypto_blake2b(hash.data(), hash.size(), reinterpret_cast<const std::uint8_t*>(token.data()), token.size());
    return hex(hash.data(), hash.size());
}

}
