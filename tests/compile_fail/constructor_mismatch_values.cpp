// Must not compile: Server's dependencies are declared from outside, so it is constructed
// from Logger& and Config*, in that order; its constructor takes them the other way round.
#include <keel.hpp>

struct Logger {};
struct Config {};
struct Server {
    Server(Config*, Logger&) {}
};
template <>
struct keel::dependencies<Server> : keel::uses<Logger, keel::optional<Config>> {};

using Parts = keel::composition<Logger, Config, Server>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
