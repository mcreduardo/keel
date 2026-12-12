// Must not compile: Storage is not a component of the app, and nothing provides it.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct DiskStorage : Storage {};

using Parts = keel::composition<DiskStorage>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    app.find<Storage>();
}
