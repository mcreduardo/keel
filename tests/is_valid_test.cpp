// keel::isValid<...>: one composition per check that compose<...> runs, next to a valid
// variant. Every compile-fail test of a composition also checks isValid on its own list
// (tests/compile_fail/), so the two agree on exactly the same types; this file shows that
// each kind of mistake is a plain false, in a translation unit that compiles.
#include <keel.hpp>

#include "check.hpp"

namespace {

struct Storage {
    virtual ~Storage() = default;
};
struct Cache {
    virtual ~Cache() = default;
};
struct HealthCheck {
    virtual ~HealthCheck() = default;
};

class Config : public keel::Component<> {};
class Logger : public keel::Component<Config> {};
class Server : public keel::Component<Logger> {};

// The list itself.
class Settings {};  // not a component
class Hidden : keel::Component<> {};  // private base
class Abstract : public keel::Component<> {
    virtual void handle() = 0;
};
class Undefined;

static_assert(keel::isValid<Config, Logger, Server>);
static_assert(keel::isValid<Server, Logger, Config>);  // any order
static_assert(!keel::isValid<>);
static_assert(!keel::isValid<Config, Settings>);
static_assert(!keel::isValid<Config, Hidden>);
static_assert(!keel::isValid<Config, Abstract>);
static_assert(!keel::isValid<Config, Undefined>);
static_assert(!keel::isValid<Config, Logger, Config>);

// A duplicate in a component's own list (reported by its constructor).
class TwiceLogger : public keel::Component<Logger, keel::Optional<Logger>> {};
static_assert(!keel::isValid<Config, Logger, TwiceLogger>);

// Entries that aren't dependencies (InvalidDependency): keel's base classes, a bundle, a
// misnested All, listed once or twice.
class ListedProvides : public keel::Component<keel::Provides<Storage>>, public Storage {};
class TwiceListedProvides : public keel::Component<keel::Provides<Storage>, keel::Provides<Storage>>, public Storage {};
class ListedAsync : public keel::Component<keel::AsyncInit> {};
class ListedBundle : public keel::Component<keel::Bundle<Config, Logger>> {};
static_assert(!keel::isValid<ListedProvides>);
static_assert(!keel::isValid<TwiceListedProvides>);
static_assert(!keel::isValid<ListedAsync>);
static_assert(!keel::isValid<ListedBundle, Config, Logger>);

// Missing dependency.
static_assert(!keel::isValid<Logger, Server>);
static_assert(!keel::isValid<Server>);

// Interfaces: missing, ambiguous, mixed, not derived, undeclared provider or subclass.
class DiskStorage : public keel::Component<>, public keel::Provides<Storage>, public Storage {};
class MemoryStorage : public keel::Component<>, public keel::Provides<Storage>, public Storage {};
class UsesStorage : public keel::Component<Storage> {};
class MaybeStorage : public keel::Component<keel::Optional<Storage>> {};
class AfterStorage : public keel::Component<keel::After<Storage>> {};
class AfterAllStorage : public keel::Component<keel::After<keel::All<Storage>>> {};
class NotStorage : public keel::Component<>, public keel::Provides<Storage> {};
struct StorageReader : Storage {};
struct StorageWriter : Storage {};
class AmbiguousDisk : public keel::Component<>, public keel::Provides<Storage>, public StorageReader,
                      public StorageWriter {};  // a Storage& to it would be ambiguous
class PrivateStorage : public keel::Component<>, keel::Provides<Storage>, public Storage {};
class UndeclaredStorage : public keel::Component<>, public Storage {};

static_assert(keel::isValid<UsesStorage, DiskStorage>);
static_assert(keel::isValid<MaybeStorage>);                               // absent optional
static_assert(keel::isValid<AfterStorage, DiskStorage>);
static_assert(keel::isValid<AfterStorage>);                                 // absent ordering
static_assert(!keel::isValid<AfterStorage, DiskStorage, MemoryStorage>);   // after which one?
static_assert(keel::isValid<AfterAllStorage, DiskStorage, MemoryStorage>);  // after both
static_assert(keel::isValid<AfterAllStorage>);                              // none is fine
static_assert(keel::isValid<DiskStorage, MemoryStorage>);                // nothing needs one
static_assert(!keel::isValid<UsesStorage>);
static_assert(!keel::isValid<UsesStorage, DiskStorage, MemoryStorage>);
static_assert(!keel::isValid<MaybeStorage, DiskStorage, MemoryStorage>);
static_assert(!keel::isValid<UsesStorage, NotStorage>);
static_assert(!keel::isValid<AfterStorage, NotStorage>);
static_assert(!keel::isValid<UsesStorage, AmbiguousDisk>);
static_assert(!keel::isValid<UsesStorage, PrivateStorage>);
static_assert(!keel::isValid<MaybeStorage, PrivateStorage>);
static_assert(!keel::isValid<UsesStorage, DiskStorage, PrivateStorage>);
// keel asks the components only about the types something refers to (C++20 can't list a
// class's bases): a keel::Provides<Storage> that nothing needs isn't checked.
static_assert(keel::isValid<NotStorage>);
static_assert(keel::isValid<PrivateStorage>);
static_assert(!keel::isValid<UsesStorage, UndeclaredStorage>);
static_assert(!keel::isValid<MaybeStorage, UndeclaredStorage>);
static_assert(!keel::isValid<AfterStorage, UndeclaredStorage>);
static_assert(!keel::isValid<AfterAllStorage, DiskStorage, UndeclaredStorage>);
static_assert(!keel::isValid<AfterAllStorage, NotStorage>);

class Clock : public keel::Component<> {};
class FakeClock : public Clock {};
class UsesClock : public keel::Component<Clock> {};
class SelfProvidingClock : public keel::Component<>, public keel::Provides<SelfProvidingClock> {};
class FakeSelfProvidingClock : public SelfProvidingClock {};
class UsesSelfProvidingClock : public keel::Component<SelfProvidingClock> {};
static_assert(!keel::isValid<UsesClock, FakeClock>);
static_assert(keel::isValid<UsesSelfProvidingClock, FakeSelfProvidingClock>);

// Choices: an option exists only when picked; keel::Boot<...> holds what the choices read.
class BootConfig : public keel::Component<> {};
using Boot = keel::Boot<BootConfig>;
class RedisCache : public keel::Component<>, public keel::Provides<Cache>, public Cache {};
class MemoryCache : public keel::Component<>, public keel::Provides<Cache>, public Cache {};
class PlainCache : public keel::Component<>, public keel::Provides<Cache>, public Cache {};
class UsesCache : public keel::Component<Cache> {};
class AfterCache : public keel::Component<keel::After<Cache>> {};
class MaybeCache : public keel::Component<keel::Optional<Cache>> {};
class AnyCaches : public keel::Component<keel::Optional<keel::All<Cache>>> {};
class AllCaches : public keel::Component<keel::All<Cache>> {};
struct CacheChoice : keel::Choice<RedisCache, MemoryCache> {
    static Pick choose(const BootConfig&);
};
struct MaybeRedis : keel::Choice<RedisCache, keel::None> {
    static Pick choose(const BootConfig&);
};
static_assert(keel::isValid<Boot, UsesCache, CacheChoice>);  // one Cache in every run
static_assert(keel::isValid<Boot, MaybeCache, CacheChoice>);
static_assert(keel::isValid<Boot, AnyCaches, CacheChoice>);
static_assert(keel::isValid<Boot, AllCaches, CacheChoice>);
static_assert(keel::isValid<Boot, AfterCache, CacheChoice>);
static_assert(!keel::isValid<Boot, UsesCache, MaybeRedis>);  // not in every run
static_assert(keel::isValid<Boot, MaybeCache, MaybeRedis>);
static_assert(!keel::isValid<Boot, AllCaches, MaybeRedis>);
static_assert(keel::isValid<Boot, AllCaches, MaybeRedis, PlainCache>);
static_assert(!keel::isValid<Boot, UsesCache, CacheChoice, PlainCache>);  // two at once
static_assert(!keel::isValid<Boot, AfterCache, MaybeRedis, PlainCache>);
static_assert(keel::isValid<Boot, CacheChoice, PlainCache>);  // nothing needs one Cache

// A component of an option: required from outside it, or from the same option.
class NeedsRedis : public keel::Component<RedisCache> {};
class MaybeRedisUser : public keel::Component<keel::Optional<RedisCache>> {};
using RedisWithUser = keel::Bundle<RedisCache, NeedsRedis>;
struct BundleChoice : keel::Choice<RedisWithUser, MemoryCache> {
    static Pick choose(const BootConfig&);
};
struct NeedsRedisChoice : keel::Choice<NeedsRedis, keel::None> {
    static Pick choose(const BootConfig&);
};
static_assert(!keel::isValid<Boot, NeedsRedis, CacheChoice>);
static_assert(keel::isValid<Boot, MaybeRedisUser, CacheChoice>);
static_assert(keel::isValid<Boot, UsesCache, BundleChoice>);
static_assert(!keel::isValid<Boot, NeedsRedisChoice, CacheChoice>);  // another choice's option

// Two independent choices.
struct StorageChoice : keel::Choice<DiskStorage, MemoryStorage> {
    static Pick choose(const BootConfig&);
};
static_assert(keel::isValid<Boot, UsesCache, CacheChoice, UsesStorage, StorageChoice>);

// keel::Boot<...>: only what choose() reads, nothing outside it, listed once.
class BootNeedsLogger : public keel::Component<Logger> {};
struct ByLogger : keel::Choice<RedisCache, MemoryCache> {
    static Pick choose(const BootNeedsLogger&);
};
struct ReadsConfig : keel::Choice<RedisCache, MemoryCache> {
    static Pick choose(const Config&);
};
struct NoInput : keel::Choice<RedisCache, MemoryCache> {
    static Pick choose();
};
static_assert(keel::isValid<keel::Boot<BootNeedsLogger, Logger, Config>, ByLogger>);
static_assert(!keel::isValid<keel::Boot<BootNeedsLogger>, Logger, Config, ByLogger>);  // depends on main
static_assert(!keel::isValid<keel::Boot<BootConfig, Config>, CacheChoice>);            // Config not needed
static_assert(!keel::isValid<Boot, Config>);                                           // no choice
static_assert(!keel::isValid<Boot, keel::Boot<>, CacheChoice>);                        // listed twice
static_assert(!keel::isValid<Boot, Config, ReadsConfig>);                              // reads outside boot
static_assert(keel::isValid<NoInput, UsesCache>);                                      // no boot needed

// choose(): one static function, returning Pick, taking references.
struct NoChoose : keel::Choice<RedisCache, MemoryCache> {};
struct WrongReturn : keel::Choice<RedisCache, MemoryCache> {
    static int choose(const BootConfig&);
};
struct ByValue : keel::Choice<RedisCache, MemoryCache> {
    static Pick choose(BootConfig);
};
static_assert(!keel::isValid<Boot, NoChoose>);
static_assert(!keel::isValid<Boot, WrongReturn>);
static_assert(!keel::isValid<Boot, ByValue>);

// Options: each once, no choice inside one, not also listed.
struct Repeated : keel::Choice<RedisCache, RedisCache> {
    static Pick choose(const BootConfig&);
};
struct Nested : keel::Choice<CacheChoice, keel::None> {
    static Pick choose(const BootConfig&);
};
static_assert(!keel::isValid<Boot, Repeated>);
static_assert(!keel::isValid<Boot, Nested>);
static_assert(!keel::isValid<Boot, CacheChoice, RedisCache>);

// Invalid entries.
class ConstOptional : public keel::Component<keel::Optional<const Config>> {};
class NestedOptional : public keel::Component<keel::Optional<keel::Optional<Config>>> {};
static_assert(!keel::isValid<Config, ConstOptional>);
// keel::Provides<const Storage> (or any I no dependency could name) is rejected where the
// component is constructed (tests/compile_fail/invalid_provides.cpp). isValid doesn't see
// construction, nor an I nothing refers to, so it says true.
class ConstProvides : public keel::Component<>, public keel::Provides<const Storage>, public Storage {};
static_assert(keel::isValid<ConstProvides>);
static_assert(!keel::isValid<Config, NestedOptional>);

// Collections.
class DatabaseCheck : public keel::Component<>, public keel::Provides<HealthCheck>, public HealthCheck {};
class LeftOutCheck : public keel::Component<>, public HealthCheck {};
class OptionCheck : public keel::Component<>, public keel::Provides<HealthCheck>, public HealthCheck {};
struct CheckChoice : keel::Choice<OptionCheck, keel::None> {
    static Pick choose(const BootConfig&);
};
class AllChecks : public keel::Component<keel::All<HealthCheck>> {};
class AnyChecks : public keel::Component<keel::Optional<keel::All<HealthCheck>>> {};
class MisnestedChecks : public keel::Component<keel::All<keel::Optional<HealthCheck>>> {};
static_assert(keel::isValid<AllChecks, DatabaseCheck>);
static_assert(keel::isValid<AnyChecks>);
static_assert(!keel::isValid<AllChecks>);
static_assert(!keel::isValid<AllChecks, DatabaseCheck, LeftOutCheck>);
static_assert(!keel::isValid<AnyChecks, LeftOutCheck>);
static_assert(!keel::isValid<Boot, AllChecks, CheckChoice>);
static_assert(keel::isValid<Boot, AllChecks, CheckChoice, DatabaseCheck>);
static_assert(keel::isValid<Boot, AnyChecks, CheckChoice>);
// A provider of HealthCheck that lists a collection of HealthCheck depends on itself: a cycle,
// whatever the other providers are. So does a subclass that inherits both.
class CompositeCheck : public keel::Component<keel::All<HealthCheck>>, public keel::Provides<HealthCheck>,
                       public HealthCheck {};
class SubCompositeCheck : public CompositeCheck {};
class OptionalCompositeCheck : public keel::Component<keel::Optional<keel::All<HealthCheck>>>,
                               public keel::Provides<HealthCheck>, public HealthCheck {};
class AfterCheck : public keel::Component<keel::After<HealthCheck>>, public keel::Provides<HealthCheck>,
                   public HealthCheck {};
class AfterAllCheck : public keel::Component<keel::After<keel::All<HealthCheck>>>,
                      public keel::Provides<HealthCheck>, public HealthCheck {};
static_assert(!keel::isValid<CompositeCheck>);
static_assert(!keel::isValid<Boot, CompositeCheck, CheckChoice>);
static_assert(!keel::isValid<Boot, CompositeCheck, CheckChoice, DatabaseCheck>);
static_assert(!keel::isValid<SubCompositeCheck, DatabaseCheck>);
static_assert(!keel::isValid<OptionalCompositeCheck>);
static_assert(!keel::isValid<AfterCheck>);
static_assert(!keel::isValid<AfterCheck, DatabaseCheck>);  // a cycle, not an ambiguity
static_assert(!keel::isValid<AfterAllCheck>);
static_assert(!keel::isValid<AfterAllCheck, DatabaseCheck>);
// The aggregator provides another interface instead.
struct HealthReport {
    virtual ~HealthReport() = default;
};
class ReportCheck : public keel::Component<keel::All<HealthCheck>>, public keel::Provides<HealthReport>,
                    public HealthReport {};
static_assert(keel::isValid<ReportCheck, DatabaseCheck>);
static_assert(!keel::isValid<MisnestedChecks, DatabaseCheck>);

// Cycles.
class P;
class Q;
class P : public keel::Component<Q> {};
class Q : public keel::Component<keel::After<P>> {};
static_assert(!keel::isValid<P, Q>);

// Types that can't be components or dependencies at all: still a plain false.
class ReferenceEntry : public keel::Component<Config&> {};
class ConstEntry : public keel::Component<const Config> {};
static_assert(!keel::isValid<Config&>);
static_assert(!keel::isValid<void() const>);
static_assert(!keel::isValid<int>);
static_assert(!keel::isValid<keel::Bundle<int&>>);
static_assert(!keel::isValid<Config, ReferenceEntry>);
static_assert(!keel::isValid<Config, ConstEntry>);

// A class that derives from keel's internal base, but not from keel::Component<...>.
class Raw : public keel::detail::ComponentBase {};
static_assert(!keel::isValid<Raw>);

// Members named like keel::Component's own don't confuse keel.
class OwnNames : public keel::Component<Config>, public keel::Provides<Storage>, public Storage {
public:
    using Entries = int;
    using RequiredDependencies = keel::Bundle<>;
    using ListedProvides = void;
    [[maybe_unused]] static constexpr bool uniqueEntries = false;
};
static_assert(keel::isValid<Config, OwnNames, UsesStorage>);
static_assert(!keel::isValid<OwnNames>);  // still needs Config

// Bundles: as a dependency, or reached twice.
using Core = keel::Bundle<Config, Logger>;
class NeedsCore : public keel::Component<Core> {};
class AfterCore : public keel::Component<keel::After<Core>> {};
class MaybeCore : public keel::Component<keel::Optional<Core>> {};
static_assert(!keel::isValid<Core, NeedsCore>);
static_assert(!keel::isValid<Core, AfterCore>);
static_assert(!keel::isValid<Core, MaybeCore>);
static_assert(keel::isValid<Core, Server>);
static_assert(!keel::isValid<Core, Core>);
static_assert(!keel::isValid<Core, keel::Bundle<Core, Server>>);
static_assert(!keel::isValid<const Core>);

// Several mistakes at once.
static_assert(!keel::isValid<Server, UsesStorage, P, Q>);

// Constructor arguments are not part of the check: compose<...>(args...) supplies them.
class Port : public keel::Component<> {
public:
    explicit Port(int number) : number_(number) {}
    int number() const { return number_; }

private:
    int number_;
};
static_assert(keel::isValid<Port>);

// The reporting form: true, or the error.
static_assert(keel::requireValid<Config, Logger, Server>);
static_assert(keel::requireValid<Core, Server, Port>);

}  // namespace

TEST(is_valid_is_an_ordinary_constant) {
    constexpr bool production = keel::isValid<UsesStorage, DiskStorage>;
    constexpr bool broken = keel::isValid<UsesStorage>;
    CHECK(production);
    CHECK(!broken);
    auto app = keel::compose<Port>(8080);
    CHECK(app.getComponent<Port>().number() == 8080);
}

TEST(members_named_like_keels_dont_matter) {
    auto app = keel::compose<UsesStorage, OwnNames, Config>();
    app.init();
    CHECK(&app.getComponent<Storage>() == static_cast<Storage*>(&app.getComponent<OwnNames>()));
}
