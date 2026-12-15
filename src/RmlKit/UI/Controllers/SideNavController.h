#pragma once

#include "RmlKit/UI/Models/Persisted.h"
#include "RmlKit/UI/Models/State.h"

namespace RmlKit::UI {

class Model;

//! The state of <side-nav>: sideNavWide shows the labels, sideNavDrawer opens it over a narrow window, sideNavMenu opens the menu of <side-nav-account>.
class SideNavController {
public:
    explicit SideNavController(Model& model);
    SideNavController(const SideNavController&) = delete;
    SideNavController& operator=(const SideNavController&) = delete;

private:
    Persisted<bool> wide;
    State<bool> drawer;
    State<bool> menu;
};

}
