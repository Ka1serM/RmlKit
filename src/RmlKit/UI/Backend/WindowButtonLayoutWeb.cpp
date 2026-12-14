#include "RmlKit/UI/Backend/WindowButtonLayout.h"

namespace RmlKit::UI {

void keepGtkOutOfProcess() {}

const WindowButtonLayout& getWindowButtonLayout() {
    static const WindowButtonLayout layout{"windows", {}, {}};
    return layout;
}

}
