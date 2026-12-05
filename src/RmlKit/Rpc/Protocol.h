#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "RmlKit/Core/Error.h"
#include "RmlKit/Rpc/Method.h"
#include "RmlKit/Rpc/Wire.h"

namespace RmlKit::Rpc {

//! Session goes from the server to the app when the user logs in or out; Resume goes from the app to the server with the saved token after each connect.
enum class Kind : std::uint8_t { Request = 1, Response = 2, Failure = 3, Event = 4, Session = 5, Resume = 6 };

//! An empty token and user: nobody is logged in.
struct SessionInfo {
    std::string token;
    std::string user;
};

constexpr bool hasCall(const Kind kind) {
    return kind == Kind::Request || kind == Kind::Response || kind == Kind::Failure;
}

constexpr bool hasId(const Kind kind) {
    return kind == Kind::Request || kind == Kind::Event;
}

struct Header {
    Kind kind{};
    std::uint32_t call = 0;
    std::uint64_t id = 0;
};

inline std::vector<std::byte> encodeHeader(const Header& header) {
    std::vector<std::byte> bytes;
    Writer writer(bytes);
    writer.write(header.kind);
    if (hasCall(header.kind))
        writer.write(header.call);
    if (hasId(header.kind))
        writer.write(header.id);
    return bytes;
}

template <typename T>
std::vector<std::byte> encodeMessage(const Header& header, const T& payload) {
    std::vector<std::byte> bytes = encodeHeader(header);
    Writer(bytes).write(payload);
    return bytes;
}

inline std::vector<std::byte> encodeFailure(const std::uint32_t call, const Core::Error& error) {
    std::vector<std::byte> bytes = encodeHeader({.kind = Kind::Failure, .call = call});
    Writer writer(bytes);
    writer.write(error.code);
    writer.write(error.message);
    return bytes;
}

struct Message {
    Header header;
    std::span<const std::byte> payload;
};

inline std::expected<Message, Core::Error> decodeMessage(const std::span<const std::byte> bytes) {
    Reader reader(bytes);
    Message message;
    if (!reader.read(message.header.kind))
        return Core::fail("bad-message", "The message has no kind.");
    const Kind kind = message.header.kind;
    if (kind < Kind::Request || kind > Kind::Resume)
        return Core::fail("bad-message", "The message has an unknown kind.");
    if (hasCall(kind) && !reader.read(message.header.call))
        return Core::fail("bad-message", "The message has no call number.");
    if (hasId(kind) && !reader.read(message.header.id))
        return Core::fail("bad-message", "The message has no method or event id.");
    message.payload = reader.rest();
    return message;
}

inline Core::Error decodeFailure(const std::span<const std::byte> payload) {
    Reader reader(payload);
    Core::Error error;
    if (!reader.read(error.code) || !reader.read(error.message) || !reader.atEnd())
        return {"bad-message", "The server sent a failure that RmlKit cannot read."};
    return error;
}

}
