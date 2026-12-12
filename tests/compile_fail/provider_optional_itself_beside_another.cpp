// Must not compile: Wrapper provides Storage and lists keel::optional<Storage>, which names
// Wrapper too: a cycle, not an ambiguity, though DiskStorage provides it as well.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct DiskStorage : Storage {
    using provides = keel::implements<Storage>;
};
struct Wrapper : Storage {
    using dependencies = keel::uses<keel::optional<Storage>>;
    using provides = keel::implements<Storage>;
    explicit Wrapper(dependencies) {}
};

using Parts = keel::composition<Wrapper, DiskStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
