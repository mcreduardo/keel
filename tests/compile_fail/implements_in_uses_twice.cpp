// Must not compile: keel::implements<Storage> is listed twice in keel::uses<...>. It isn't a
// dependency (one error, not one per entry).
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct DiskStorage : Storage {
    using dependencies = keel::uses<keel::implements<Storage>, keel::implements<Storage>>;
    explicit DiskStorage(dependencies) {}
};

using Parts = keel::composition<DiskStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
