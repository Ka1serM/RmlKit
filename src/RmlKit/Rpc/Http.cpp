#include "RmlKit/Rpc/Http.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <format>
#include <fstream>
#include <optional>
#include <ranges>
#include <system_error>

#include <hv/HttpContext.h>
#include <hv/HttpService.h>

namespace RmlKit::Rpc {

namespace {
constexpr std::size_t chunkSize = 256 * 1024;

struct ByteRange {
    std::uint64_t first = 0;
    std::uint64_t last = 0;
};

struct Stream {
    std::ifstream file;
    std::uint64_t remaining = 0;
    std::vector<char> buffer;
};

std::optional<std::uint64_t> parseNumber(const std::string_view text) {
    std::uint64_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc() || end != text.data() + text.size())
        return std::nullopt;
    return value;
}

//! RFC 9110 lets a server ignore a Range that it cannot read or that has several parts; a range with first >= size is unsatisfiable.
std::optional<ByteRange> parseRange(const std::string_view header, const std::uint64_t size) {
    constexpr std::string_view unit = "bytes=";
    if (!header.starts_with(unit) || header.contains(','))
        return std::nullopt;
    const std::string_view spec = header.substr(unit.size());
    const std::size_t dash = spec.find('-');
    if (dash == std::string_view::npos)
        return std::nullopt;
    const std::string_view firstText = spec.substr(0, dash);
    const std::string_view lastText = spec.substr(dash + 1);
    if (firstText.empty()) {
        const std::optional<std::uint64_t> suffix = parseNumber(lastText);
        if (!suffix)
            return std::nullopt;
        if (*suffix == 0 || size == 0)
            return ByteRange{.first = size, .last = size};
        return ByteRange{.first = size - std::min(*suffix, size), .last = size - 1};
    }
    const std::optional<std::uint64_t> first = parseNumber(firstText);
    const std::optional<std::uint64_t> last = lastText.empty() ? std::optional<std::uint64_t>(UINT64_MAX) : parseNumber(lastText);
    if (!first || !last || *last < *first)
        return std::nullopt;
    if (*first >= size)
        return ByteRange{.first = *first, .last = *first};
    return ByteRange{.first = *first, .last = std::min(*last, size - 1)};
}

bool acceptsBrotli(const std::string_view header) {
    for (const auto part : std::views::split(header, ',')) {
        std::string_view coding(part.begin(), part.end());
        const std::size_t parameters = coding.find(';');
        const std::string_view quality = parameters == std::string_view::npos ? std::string_view() : coding.substr(parameters + 1);
        coding = coding.substr(0, parameters);
        while (coding.starts_with(' '))
            coding.remove_prefix(1);
        while (coding.ends_with(' '))
            coding.remove_suffix(1);
        if (coding == "br")
            return !quality.contains("q=0") || quality.contains("q=0.");
    }
    return false;
}

std::string contentTypeOf(const std::filesystem::path& file) {
    const std::string extension = file.extension().string();
    const char* const type = extension.empty() ? nullptr : http_content_type_str_by_suffix(extension.c_str() + 1);
    return type ? type : "application/octet-stream";
}

//! The plain name for old browsers, and the UTF-8 name in filename* (RFC 6266).
std::string contentDisposition(const std::string_view fileName) {
    std::string plain;
    std::string encoded;
    for (const char character : fileName) {
        const auto byte = static_cast<unsigned char>(character);
        plain += byte < 0x20 || byte > 0x7E || character == '"' || character == '\\' ? '_' : character;
        if (std::isalnum(byte) || std::string_view("-._~").contains(character))
            encoded += character;
        else
            encoded += std::format("%{:02X}", byte);
    }
    return std::format("attachment; filename=\"{}\"; filename*=UTF-8''{}", plain, encoded);
}

void pump(hv::HttpResponseWriter& writer, Stream& stream) {
    if (stream.remaining == 0)
        return;
    const auto count = static_cast<std::streamsize>(std::min<std::uint64_t>(stream.buffer.size(), stream.remaining));
    if (!stream.file.read(stream.buffer.data(), count)) {
        writer.close(true);
        return;
    }
    stream.remaining -= static_cast<std::uint64_t>(count);
    if (writer.WriteBody(stream.buffer.data(), static_cast<int>(count)) < 0) {
        writer.close(true);
        return;
    }
    if (stream.remaining != 0)
        return;
    stream.file.close();
    writer.End();
}

//! Sends the file, or the part that the Range asks for, in chunks: each chunk waits until the socket took the previous one.
int sendFile(const HttpContextPtr& context, const std::filesystem::path& file) {
    std::error_code error;
    const std::uint64_t size = std::filesystem::file_size(file, error);
    if (error)
        return HTTP_STATUS_NOT_FOUND;
    HttpResponse& response = *context->response;
    response.SetHeader("Accept-Ranges", "bytes");
    ByteRange range{.first = 0, .last = size - 1};
    http_status status = HTTP_STATUS_OK;
    if (const std::optional<ByteRange> asked = parseRange(context->request->GetHeader("Range"), size)) {
        if (asked->first >= size) {
            response.SetHeader("Content-Range", std::format("bytes */{}", size));
            return HTTP_STATUS_RANGE_NOT_SATISFIABLE;
        }
        range = *asked;
        status = HTTP_STATUS_PARTIAL_CONTENT;
        response.SetHeader("Content-Range", std::format("bytes {}-{}/{}", range.first, range.last, size));
    }
    if (size == 0)
        return HTTP_STATUS_OK;
    auto stream = std::make_shared<Stream>();
    stream->file.open(file, std::ios::binary);
    if (!stream->file || !stream->file.seekg(static_cast<std::streamoff>(range.first)))
        return HTTP_STATUS_NOT_FOUND;
    stream->remaining = range.last - range.first + 1;
    response.status_code = status;
    response.SetHeader("Content-Length", std::to_string(stream->remaining));
    hv::HttpResponseWriter& writer = *context->writer;
    if (context->request->method == HTTP_HEAD) {
        writer.EndHeaders();
        writer.End();
        return HTTP_STATUS_UNFINISHED;
    }
    stream->buffer.resize(static_cast<std::size_t>(std::min<std::uint64_t>(chunkSize, stream->remaining)));
    writer.onwrite = [&writer, stream](HBuf*) {
        if (writer.isWriteComplete())
            pump(writer, *stream);
    };
    writer.EndHeaders();
    return HTTP_STATUS_UNFINISHED;
}

//! The path of the file below the folder; nullopt when a part of the path leaves the folder.
std::optional<std::filesystem::path> relativeFile(const std::string_view path) {
    std::filesystem::path relative;
    for (const auto part : std::views::split(path, '/')) {
        const std::string_view segment(part.begin(), part.end());
        if (segment == ".." || segment.contains('\\') || segment.contains(':') || segment.contains('\0'))
            return std::nullopt;
        if (!segment.empty() && segment != ".")
            relative /= std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(segment.data()), segment.size()));
    }
    if (path.ends_with('/') || relative.empty())
        relative /= "index.html";
    return relative;
}
}

HttpRoutes::HttpRoutes(std::filesystem::path webFolder, std::recursive_mutex& handlerMutex) : webFolder(std::move(webFolder)), handlerMutex(handlerMutex) {}

void HttpRoutes::addDownload(std::string prefix, DownloadHandler handler) {
    downloads.emplace_back(std::move(prefix), std::move(handler));
}

int HttpRoutes::admit(HttpRequest& request) const {
    if (request.method != HTTP_GET && request.method != HTTP_HEAD)
        return HTTP_STATUS_METHOD_NOT_ALLOWED;
    const std::string length = request.GetHeader("Content-Length");
    if ((!length.empty() && length != "0") || !request.GetHeader("Transfer-Encoding").empty())
        return HTTP_STATUS_BAD_REQUEST;
    return HTTP_STATUS_NEXT;
}

int HttpRoutes::handle(const HttpContextPtr& context) {
    const std::string path = context->request->Path();
    for (auto& [prefix, handler] : downloads)
        if (path.starts_with(prefix))
            return download(context, handler, std::string_view(path).substr(prefix.size()));
    if (webFolder.empty())
        return HTTP_STATUS_NOT_FOUND;
    return serveStatic(context, path);
}

int HttpRoutes::download(const HttpContextPtr& context, DownloadHandler& handler, const std::string_view rest) {
    Result<Download> found;
    {
        const std::scoped_lock lock(handlerMutex);
        found = handler(rest);
    }
    if (!found) {
        context->response->SetHeader("Content-Type", "text/plain; charset=utf-8");
        context->response->body = found.error().message;
        return HTTP_STATUS_FORBIDDEN;
    }
    context->response->SetHeader("Content-Type", contentTypeOf(found->fileName));
    context->response->SetHeader("Content-Disposition", contentDisposition(found->fileName));
    context->response->SetHeader("Cache-Control", "no-store");
    return sendFile(context, found->file);
}

int HttpRoutes::serveStatic(const HttpContextPtr& context, const std::string_view path) {
    const std::optional<std::filesystem::path> relative = relativeFile(path);
    if (!relative)
        return HTTP_STATUS_NOT_FOUND;
    HttpResponse& response = *context->response;
    //! SharedArrayBuffer, and so the threads of a WebAssembly build, needs a cross-origin isolated page.
    response.SetHeader("Cross-Origin-Opener-Policy", "same-origin");
    response.SetHeader("Cross-Origin-Embedder-Policy", "require-corp");
    response.SetHeader("Content-Type", contentTypeOf(*relative));
    response.SetHeader("Vary", "Accept-Encoding");
    response.SetHeader("Cache-Control", "no-cache");
    std::filesystem::path file = webFolder / *relative;
    std::filesystem::path compressed = file;
    compressed += ".br";
    std::error_code error;
    if (acceptsBrotli(context->request->GetHeader("Accept-Encoding")) && std::filesystem::is_regular_file(compressed, error)) {
        response.SetHeader("Content-Encoding", "br");
        file = std::move(compressed);
    }
    if (!std::filesystem::is_regular_file(file, error))
        return HTTP_STATUS_NOT_FOUND;
    const auto modified = std::filesystem::last_write_time(file, error);
    const std::string tag =
        std::format("\"{:x}-{:x}{}\"", std::filesystem::file_size(file, error), modified.time_since_epoch().count(), file.extension().string());
    response.SetHeader("ETag", tag);
    if (context->request->GetHeader("If-None-Match") == tag)
        return HTTP_STATUS_NOT_MODIFIED;
    return sendFile(context, file);
}

}
