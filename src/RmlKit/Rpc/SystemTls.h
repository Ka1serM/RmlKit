#pragma once

#include <ixwebsocket/IXSocketTLSOptions.h>

namespace RmlKit::Rpc {

//! The options point at the PEM bundle of the distribution on Linux and carry the roots of the Root store as PEM on Windows.
ix::SocketTLSOptions systemTlsOptions();

}
