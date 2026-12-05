#include "RmlKit/UI/Models/State.h"

#include <algorithm>

namespace RmlKit::UI {

Signal::~Signal() {
    for (Computation* dependent : dependents)
        std::erase(dependent->sources, this);
}

void Signal::track() const {
    Computation* reader = Computation::current;
    if (!reader || std::ranges::contains(dependents, reader))
        return;
    dependents.push_back(reader);
    reader->sources.push_back(this);
}

void Signal::notify() {
    const std::vector<Computation*> notified = dependents;
    for (Computation* dependent : notified)
        dependent->changed();
}

Computation::~Computation() {
    unlink();
}

void Computation::unlink() {
    for (const Signal* source : sources)
        std::erase(source->dependents, this);
    sources.clear();
}

void Computation::changed() {
    if (running)
        fatal("A derived value or an effect changes a state that it reads itself");
    rerun();
}

}
