#pragma once

#include <string>

#include "RmlKit/Rpc/Protocol.h"

namespace RmlKit::Rpc {

//! The session that the app saved for its id: a file in the app's data folder on the desktop, localStorage in the browser. Empty without an id or a saved session.
SessionInfo loadSession(const std::string& app);

//! Saves the session for the next start; an empty token deletes it.
void saveSession(const std::string& app, const SessionInfo& session);

}
