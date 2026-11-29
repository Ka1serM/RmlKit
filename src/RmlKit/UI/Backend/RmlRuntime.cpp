#include "RmlKit/UI/Backend/RmlRuntime.h"

#include <format>

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/Factory.h>

#include "RmlKit/UI/Backend/ComponentHandler.h"
#include "RmlKit/UI/Backend/EmbeddedResources.h"
#include "RmlKit/UI/Backend/Fatal.h"
#include "RmlKit/UI/Backend/TextSelection.h"

namespace RmlKit::UI {

RmlRuntime::RmlRuntime(Window& window)
    : system(window.getNative()), textureLoading(window.getRenderer())
#if RMLKIT_VIDEO
      ,
      videoConverter(window.getRenderer()), video(videoConverter, videos)
#endif
{
    Rml::SetSystemInterface(&system);
    Rml::SetRenderInterface(&window.getRenderer());
    Rml::SetFileInterface(&files);
    Rml::SetFontEngineInterface(&fonts);
    if (!Rml::Initialise())
        fatal("RmlUi failed to initialize");
    TextSelection::registerUserSelect();
    Rml::Factory::RegisterElementInstancer("virtual-grid", &virtualGrid);
    Rml::Factory::RegisterElementInstancer("spinner", &spinner);
    Rml::Factory::RegisterElementInstancer("splitter", &splitter);
    Rml::Factory::RegisterElementInstancer("color-picker", &colorPicker);
    Rml::Factory::RegisterElementInstancer("code-editor", &codeEditor);
    Rml::Factory::RegisterElementInstancer("line-chart", &lineChart);
    Rml::Factory::RegisterElementInstancer("rename-input", &renameInput);
    Rml::Factory::RegisterDecoratorInstancer("texture-loading", &textureLoading);
#if RMLKIT_VIDEO
    Rml::Factory::RegisterElementInstancer("video", &video);
#endif

    for (const char* folder : {"UI/RmlKit/Components", "UI/Components"})
        ComponentHandler::registerFolder(folder);
    styles.emplace();
    for (const char* folder : {"UI/RmlKit/Fonts", "UI/Fonts"})
        for (const std::string& font : EmbeddedResources::list(folder)) {
            if (!font.ends_with(".ttf"))
                continue;
            const Rml::String path = std::format("{}/{}", folder, font);
            if (!Rml::LoadFontFace(path))
                fatal(std::format("RmlUi cannot load the font {}", path));
        }
}

RmlRuntime::~RmlRuntime() {
    styles.reset();
    Rml::Shutdown();
}

}
