// Must not compile: Flusher comes after the one Cache, and when RedisCache is picked there
// are two.
#include <keel.hpp>

struct Cache {
    virtual ~Cache() = default;
};
struct Config {};
struct RedisCache : Cache {
    using provides = keel::implements<Cache>;
};
struct MemoryCache : Cache {
    using provides = keel::implements<Cache>;
};
struct Redis : keel::choice<RedisCache, keel::none> {
    static selection choose(const Config&) { return select<RedisCache>(); }
};
struct Flusher {
    using ordering = keel::after<Cache>;
};

using Parts = keel::composition<keel::boot<Config>, Flusher, MemoryCache, Redis>;
static_assert(!keel::is_valid<Parts>, "is_valid disagrees with keel::app");

int main() {
    keel::app<Parts> app;
}
