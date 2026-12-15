#include "RmlKit/Rpc/SystemTls.h"

#include <string>

#if PLATFORM_LINUX
#include <algorithm>
#include <array>
#include <filesystem>
#elif PLATFORM_WINDOWS
#include <windows.h>
#endif

namespace RmlKit::Rpc {

namespace {

#if PLATFORM_LINUX
//! Each distribution keeps its root certificate bundle at one of these paths.
constexpr std::array<const char*, 4> rootCertificateBundles{"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "/etc/ssl/ca-bundle.pem",
                                                            "/etc/ssl/cert.pem"};
#elif PLATFORM_WINDOWS
//! The Root store of the user includes the roots of the machine; Wine builds it from the certificates of the host.
std::string windowsRootCertificates() {
    std::string pem;
    HCERTSTORE store = CertOpenSystemStoreW(0, L"ROOT");
    if (!store)
        return pem;
    for (PCCERT_CONTEXT certificate = CertEnumCertificatesInStore(store, nullptr); certificate; certificate = CertEnumCertificatesInStore(store, certificate)) {
        if ((certificate->dwCertEncodingType & X509_ASN_ENCODING) == 0)
            continue;
        DWORD size = 0;
        if (!CryptBinaryToStringA(certificate->pbCertEncoded, certificate->cbCertEncoded, CRYPT_STRING_BASE64HEADER, nullptr, &size))
            continue;
        std::string text(size, '\0');
        if (CryptBinaryToStringA(certificate->pbCertEncoded, certificate->cbCertEncoded, CRYPT_STRING_BASE64HEADER, text.data(), &size)) {
            text.resize(size);
            pem += text;
        }
    }
    CertCloseStore(store, 0);
    return pem;
}
#endif

}

ix::SocketTLSOptions systemTlsOptions() {
    ix::SocketTLSOptions options;
#if PLATFORM_LINUX
    const auto bundle = std::ranges::find_if(rootCertificateBundles, [](const char* path) {
        std::error_code error;
        return std::filesystem::exists(path, error);
    });
    if (bundle != rootCertificateBundles.end())
        options.caFile = *bundle;
#elif PLATFORM_WINDOWS
    //! IXWebSocket opens only an existing Root store of the user, which a new Wine prefix lacks, so the options carry the roots as PEM.
    static const std::string roots = windowsRootCertificates();
    if (!roots.empty())
        options.caFile = roots;
#endif
    return options;
}

}
