// Must not compile: MemoryCache lists Cache in keel::implements<...> but doesn't derive from
// it. run(&Cache::kind) adds no second error.
#include <keel.hpp>

struct Cache {
    virtual ~Cache() = default;
    virtual int kind() = 0;
};
struct RedisCache : Cache {
    using provides = keel::implements<Cache>;
    int kind() override { return 1; }
};
struct MemoryCache {
    using provides = keel::implements<Cache>;
};

using Parts = keel::composition<RedisCache, MemoryCache>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    return app.run(&Cache::kind);
}
