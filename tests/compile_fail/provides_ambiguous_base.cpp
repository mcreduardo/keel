// Must not compile: DiskStorage derives from Storage twice (through Reader and Writer), so a
// Storage& to it would be ambiguous. The root's get<Storage>() adds no second error.
#include <keel.hpp>

struct Storage {
    virtual ~Storage() = default;
};
struct Reader : Storage {};
struct Writer : Storage {};
struct DiskStorage : Reader, Writer {
    using provides = keel::implements<Storage>;
};

using Parts = keel::composition<DiskStorage>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    app.get<Storage>();
}
