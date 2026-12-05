#pragma once

#include "RmlKit/UI/Backend/Fatal.h"

namespace RmlKit::Rpc {
class Client;
}

namespace RmlKit::UI {

class Application;
class Model;

//! What a State, a Derived, a Query or an Action binds to: a model, and the client of a server. An app gives this.
class Scope {
public:
    Scope(Model& model, Rpc::Client* client = nullptr) : model(model), client(client) {}
    Scope(Application* application);

    Model& getModel() const { return model; }
    Rpc::Client& getClient() const {
        if (!client)
            fatal("A query or an action needs a server: set the server URL in AppIdentity, or give a client to the scope");
        return *client;
    }

private:
    Model& model;
    Rpc::Client* client;
};

}
