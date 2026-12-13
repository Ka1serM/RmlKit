#include "RmlKit/UI/Backend/FileDrop.h"

#include <emscripten/emscripten.h>

namespace RmlKit::UI {

namespace {

FileDrop* browserDrop = nullptr;

}

void FileDrop::registerBrowserDrop(FileDrop* drop) {
    browserDrop = drop;
}

}

extern "C" EMSCRIPTEN_KEEPALIVE void rmlkit_file_dropped(const float x, const float y, const char* path) {
    if (RmlKit::UI::browserDrop)
        RmlKit::UI::browserDrop->drop(x, y, path);
}

extern "C" EMSCRIPTEN_KEEPALIVE void rmlkit_file_drop_complete() {
    if (RmlKit::UI::browserDrop)
        RmlKit::UI::browserDrop->complete();
}
