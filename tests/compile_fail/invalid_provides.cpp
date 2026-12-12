// Must not compile: keel::implements<const Storage> could never match a dependency.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct DiskStorage : Storage {
    using provides = keel::implements<const Storage>;
};

using Parts = keel::composition<DiskStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
