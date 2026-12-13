#pragma once

#include <ixwebsocket/IXSocketTLSOptions.h>

namespace RmlKit::Rpc {

//! Mbed TLS reads the Windows root store but not a Linux one, so on Linux the options point at the PEM bundle of the distribution.
ix::SocketTLSOptions systemTlsOptions();

}
