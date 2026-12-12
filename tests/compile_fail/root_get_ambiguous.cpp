// Must not compile: two components provide Storage, so the root can't get "the" Storage.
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

using Parts = keel::composition<DiskStorage, MemoryStorage>;
static_assert(keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    app.get<Storage>();
}
