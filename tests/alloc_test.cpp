// Lookups don't allocate: app::get<T>() and app::find<T>() (found or not), through an interface
// or a choice's option, and a component's spans of keel::all<I> (keel owns the arrays).
//
// Its own executable, because it replaces the global operator new to count allocations.

#include <keel.hpp>

#include "check.hpp"

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>

namespace {

std::atomic<bool> counting{false};
std::atomic<std::size_t> allocations{0};

void* allocate(std::size_t size) {
    if (counting) ++allocations;
    if (void* p = std::malloc(size == 0 ? 1 : size)) return p;
    throw std::bad_alloc();
}

// The allocations made by fn.
template <class Fn>
std::size_t allocationsOf(Fn fn) {
    allocations = 0;
    counting = true;
    fn();
    counting = false;
    return allocations;
}

}  // namespace

void* operator new(std::size_t size) { return allocate(size); }
void* operator new[](std::size_t size) { return allocate(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace alloc {

constexpr int rounds = 1000;

struct Config {
    bool redis = false;
};

struct Logger {};

struct Metrics {};

class Cache {
public:
    virtual ~Cache() = default;
};

class RedisCache : public Cache {
public:
    using dependencies = keel::uses<Config>;
    using provides = keel::implements<Cache>;
    explicit RedisCache(dependencies) {}
};
class MemoryCache : public Cache {
public:
    using dependencies = keel::uses<Config>;
    using provides = keel::implements<Cache>;
    explicit MemoryCache(dependencies) {}
};

struct CacheChoice : keel::choice<RedisCache, MemoryCache> {
    static selection choose(const Config& config) { return config.redis ? select<RedisCache>() : select<MemoryCache>(); }
};

class Check {
public:
    virtual ~Check() = default;
};

class DiskCheck : public Check {
public:
    using provides = keel::implements<Check>;
};
class NetCheck : public Check {
public:
    using provides = keel::implements<Check>;
};

class Plugin {
public:
    virtual ~Plugin() = default;
};

class Server {
public:
    using dependencies =
        keel::uses<Logger, keel::optional<Metrics>, Cache, keel::all<Check>, keel::optional<keel::all<Plugin>>>;
    explicit Server(dependencies d) : deps(d) {}
    dependencies deps;
};

using App = keel::app<keel::composition<keel::boot<Config>, Logger, Metrics, CacheChoice, DiskCheck, NetCheck, Server>>;

}  // namespace alloc

using namespace alloc;

TEST(lookups_do_not_allocate) {
    App app;
    const Logger* logger = &app.get<Logger>();
    const Cache* cache = &app.get<MemoryCache>();  // Config::redis is false
    std::size_t checks = 0;
    const std::size_t count = allocationsOf([&] {
        for (int i = 0; i < rounds; ++i) {
            CHECK(&app.get<Logger>() == logger);
            CHECK(&app.get<Cache>() == cache);  // an option
            CHECK(app.find<RedisCache>() == nullptr);  // the option not picked
            CHECK(app.find<Metrics>() != nullptr);
            const Server& server = app.get<Server>();
            CHECK(&server.deps.get<Cache>() == cache);
            CHECK(server.deps.find<Metrics>() == app.find<Metrics>());
            checks += server.deps.all<Check>().size();
            CHECK(server.deps.all<Plugin>().empty());
        }
    });
    CHECK(count == 0);
    CHECK(checks == 2 * rounds);
}
