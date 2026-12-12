// Must not compile: keel::optional<Storage> also needs at most one provider.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct DiskStorage : Storage {
    using provides = keel::implements<Storage>;
};
struct MemoryStorage : Storage {
    using provides = keel::implements<Storage>;
};
struct Service {
    using dependencies = keel::uses<keel::optional<Storage>>;
    explicit Service(dependencies) {}
};

using Parts = keel::composition<DiskStorage, Service, MemoryStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
