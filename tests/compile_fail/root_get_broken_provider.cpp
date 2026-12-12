// Must not compile: MemoryCache lists Cache in keel::implements<...> but doesn't derive from
// it, though no component refers to Cache. The root's get<Cache>() adds no second error.
#include <keel.hpp>

struct Cache {
    virtual ~Cache() = default;
};
struct RedisCache : Cache {
    using provides = keel::implements<Cache>;
};
struct MemoryCache {
    using provides = keel::implements<Cache>;
};

using Parts = keel::composition<RedisCache, MemoryCache>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
    app.get<Cache>();
}
