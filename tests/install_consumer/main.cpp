// Composes two components from an installed keel.hpp.
#include <keel.hpp>

struct Config {
    int port = 8080;
};

struct Server {
    using dependencies = keel::uses<Config>;
    explicit Server(dependencies d) : port(d.get<Config>().port) {}
    int port;
};

int main() {
    keel::app<keel::composition<Server, Config>> app;
    return app.get<Server>().port == 8080 ? 0 : 1;
}
