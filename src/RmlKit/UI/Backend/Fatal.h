#pragma once

#include <string_view>

#include "NoorRHI/Core/Error.h"

namespace RmlKit::UI {

//! Writes the message to stderr and shows it in a message box.
void showError(std::string_view message);
[[noreturn]] void fatal(std::string_view message);
//! Out of GPU memory and a lost GPU get advice that the user can act on, above the details.
[[noreturn]] void fatal(std::string_view message, const NoorRHI::Error& error);

}
