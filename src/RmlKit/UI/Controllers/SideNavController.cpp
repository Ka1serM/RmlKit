#include "RmlKit/UI/Controllers/SideNavController.h"

#include "RmlKit/UI/Models/Model.h"

namespace RmlKit::UI {

SideNavController::SideNavController(Model& model)
    : wide(model, "sideNavWide", "side-nav-wide", true), drawer(model, "sideNavDrawer"), menu(model, "sideNavMenu") {
    model.on("toggleSideNav", [this] {
        wide = !wide();
    });
    model.on("toggleDrawer", [this] {
        drawer = !drawer();
    });
}

}
