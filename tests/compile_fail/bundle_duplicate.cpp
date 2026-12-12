// Must not compile: both bundles contain Logger, so the flattened list has it twice.
#include <keel.hpp>

struct Config {};
struct Logger {
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies) {}
};
struct Database {
    using dependencies = keel::uses<Logger>;
    explicit Database(dependencies) {}
};
struct HttpServer {
    using dependencies = keel::uses<Logger>;
    explicit HttpServer(dependencies) {}
};

using Storage = keel::bundle<Config, Logger, Database>;
using Http = keel::bundle<Logger, HttpServer>;

using Parts = keel::composition<Storage, Http>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
