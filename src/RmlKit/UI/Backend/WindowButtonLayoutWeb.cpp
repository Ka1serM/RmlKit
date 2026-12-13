#include "RmlKit/UI/Backend/WindowButtonLayout.h"

namespace RmlKit::UI {

void drawWindowButtonsWithoutGtk() {}

const WindowButtonLayout& getWindowButtonLayout() {
    static const WindowButtonLayout layout{"windows", {}, {}};
    return layout;
}

}
