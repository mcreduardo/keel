// Must not compile: the Http bundle needs Logger, from a bundle that isn't composed.
#include <keel.hpp>

struct Logger {};
struct Router {
    using dependencies = keel::uses<Logger>;
    explicit Router(dependencies) {}
};
struct HttpServer {
    using dependencies = keel::uses<Router>;
    explicit HttpServer(dependencies) {}
};

using Core = keel::bundle<Logger>;
using Http = keel::bundle<Router, HttpServer>;

using Parts = keel::composition<Http>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
