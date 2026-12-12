// Must not compile: Repository comes after every option that provides Cache, and
// MemoryCache, one of them, needs Repository.
#include <keel.hpp>

struct Cache {
    virtual ~Cache() = default;
};
struct Repository {
    using dependencies = keel::uses<Cache>;
    explicit Repository(dependencies) {}
};
struct RedisCache : Cache {
    using provides = keel::implements<Cache>;
};
struct MemoryCache : Cache {
    using dependencies = keel::uses<Repository>;
    using provides = keel::implements<Cache>;
    explicit MemoryCache(dependencies) {}
};
struct CacheChoice : keel::choice<RedisCache, MemoryCache> {
    static selection choose() { return select<RedisCache>(); }
};

using Parts = keel::composition<Repository, CacheChoice>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
