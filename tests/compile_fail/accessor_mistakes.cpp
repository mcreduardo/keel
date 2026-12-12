// Must not compile: three accessor mistakes in one constructor, one error each.
#include <keel.hpp>

struct Config {};
struct Logger {};
struct Server {
    using dependencies = keel::uses<Config>;
    explicit Server(dependencies d) {
        d.get<Logger>();
        d.find<Config>();
        d.all<Config>();
    }
};

int main() {}
