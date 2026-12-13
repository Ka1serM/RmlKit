#include "RmlKit/Rpc/SystemTls.h"

#if PLATFORM_LINUX
#include <algorithm>
#include <array>
#include <filesystem>
#endif

namespace RmlKit::Rpc {

#if PLATFORM_LINUX
namespace {

//! Each distribution keeps its root certificate bundle at one of these paths.
constexpr std::array<const char*, 4> rootCertificateBundles{
    "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem"};

}
#endif

ix::SocketTLSOptions systemTlsOptions() {
    ix::SocketTLSOptions options;
#if PLATFORM_LINUX
    const auto bundle = std::ranges::find_if(rootCertificateBundles, [](const char* path) {
        std::error_code error;
        return std::filesystem::exists(path, error);
    });
    if (bundle != rootCertificateBundles.end())
        options.caFile = *bundle;
#endif
    return options;
}

}
