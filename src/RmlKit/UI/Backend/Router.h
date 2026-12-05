#pragma once

#include <functional>
#include <unordered_map>
#include <unordered_set>

#include <RmlUi/Core/Types.h>

#include "RmlKit/UI/Backend/ViewUrl.h"

namespace Rml {
class Context;
class Element;
class ElementDocument;
}

namespace RmlKit::UI {

class Model;

class Router final {
public:
    Router(Rml::Context& context, Model& model);
    Router(const Router&) = delete;
    Router& operator=(const Router&) = delete;

    void open();
    //! Before open, show does nothing: open and showUrlView show the first view.
    void show(const Rml::String& name);
    //! Gives the view to show instead of the one asked for, as a protected page that sends a logged-out user to "login".
    void guard(std::function<Rml::String(const Rml::String& name)> check) { guardView = std::move(check); }
    //! Asks the guard again for the view on screen, for example after a login or a logout.
    void recheck();
    void showFromUrl(const Rml::String& name);
    void showUrlView();
    void reload();

private:
    Rml::Element& loadView(const Rml::String& name);
    void markNavItems(const Rml::String& nav);
    void close();

    Rml::Context& context;
    Model& model;
    Rml::ElementDocument* document = nullptr;
    std::unordered_map<Rml::String, Rml::Element*> views;
    Rml::Element* shown = nullptr;
    std::unordered_set<Rml::String> visited;
    ViewUrl url;
    std::function<Rml::String(const Rml::String&)> guardView;
};

}
