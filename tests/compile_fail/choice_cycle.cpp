// Must not compile: Repository comes after every option that provides Cache, and
// MemoryCache, one of them, needs Repository.
#include <keel.hpp>

struct Cache {
    virtual ~Cache() = default;
};

class Repository : public keel::Component<Cache> {};
class RedisCache : public keel::Component<>, public keel::Provides<Cache>, public Cache {};
class MemoryCache : public keel::Component<Repository>, public keel::Provides<Cache>, public Cache {};
struct CacheChoice : keel::Choice<RedisCache, MemoryCache> {
    static Pick choose() { return pick<RedisCache>(); }
};

static_assert(!keel::isValid<Repository, CacheChoice>, "isValid disagrees with compose");

int main() {
    auto app = keel::compose<Repository, CacheChoice>();
}
