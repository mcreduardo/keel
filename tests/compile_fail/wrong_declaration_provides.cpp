// Must not compile: `using provides` takes keel::implements<Storage>, not Storage itself.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct DiskStorage : Storage {
    using provides = Storage;
};

using Parts = keel::composition<DiskStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
