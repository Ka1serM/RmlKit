#pragma once

#include <vector>

#include "RmlKit/UI/Backend/Tool.h"

namespace RmlKit::UI {

class Application;

//! The tools that read the documents of every window and act as the user, with SDL events through Application::handle.
std::vector<Tool> uiTools(Application& application);

}
