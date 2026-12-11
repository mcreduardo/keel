// Composes two components from an installed keel.hpp.
#include <keel.hpp>

struct Config : keel::Component<> {
    int port = 8080;
};

struct Server : keel::Component<Config> {
    int port = getComponent<Config>().port;
};

int main() {
    auto app = keel::compose<Server, Config>();
    return app.getComponent<Server>().port == 8080 ? 0 : 1;
}
