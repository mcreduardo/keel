// keel::is_valid<...>: one composition per check that keel::app runs, next to a valid variant.
// Every compile-fail test of a composition also checks is_valid on its own list
// (tests/compile_fail/), so the two agree on exactly the same types; this file shows that
// each kind of mistake is a plain false, in a translation unit that compiles.
#include <keel.hpp>

#include "check.hpp"

#include <string_view>

namespace {

template <class... Entries>
inline constexpr bool valid = keel::is_valid<keel::composition<Entries...>>;

// A component that uses Es... and does nothing else.
template <class... Es>
struct Uses {
    using dependencies = keel::uses<Es...>;
    explicit Uses(dependencies) {}
};
// A component that comes after Es... and does nothing else.
template <class... Es>
struct After {
    using ordering = keel::after<Es...>;
};

struct Storage {
    virtual ~Storage() = default;
};
struct Cache {
    virtual ~Cache() = default;
};
struct HealthCheck {
    virtual ~HealthCheck() = default;
};

struct Config {};
struct Logger : Uses<Config> {
    using Uses::Uses;
};
struct Server : Uses<Logger> {
    using Uses::Uses;
};

// The list itself.
struct Settings {};  // any class with a default constructor is a component
class Abstract {
    virtual void handle() = 0;
};
class Undefined;
struct Throwing {
    ~Throwing() noexcept(false) {}
};
struct NeedsAnInt {
    explicit NeedsAnInt(int) {}  // keel can't construct it
};

static_assert(valid<Config, Logger, Server>);
static_assert(valid<Server, Logger, Config>);  // any order
static_assert(valid<Config, Settings>);
static_assert(!valid<>);
static_assert(!valid<Config, Abstract>);
static_assert(!valid<Config, Undefined>);
static_assert(!valid<Config, Throwing>);
static_assert(!valid<NeedsAnInt>);
static_assert(!valid<Config, Logger, Config>);

// A duplicate in a component's own list.
struct TwiceLogger : Uses<Logger, keel::optional<Logger>> {
    using Uses::Uses;
};
static_assert(!valid<Config, Logger, TwiceLogger>);
struct UsedAndAfter : Uses<Logger> {
    using Uses::Uses;
    using ordering = keel::after<Logger>;
};
static_assert(!valid<Config, Logger, UsedAndAfter>);

// Entries that aren't dependencies (InvalidDependency): keel's markers, a bundle, listed once or twice.
struct ListedImplements : Uses<keel::implements<Storage>>, Storage {
    using Uses::Uses;
};
struct TwiceListedImplements : Uses<keel::implements<Storage>, keel::implements<Storage>>, Storage {
    using Uses::Uses;
};
struct ListedStages : Uses<keel::stages<>> {
    using Uses::Uses;
};
struct ListedBundle : Uses<keel::bundle<Config, Logger>> {
    using Uses::Uses;
};
static_assert(!valid<ListedImplements>);
static_assert(!valid<TwiceListedImplements>);
static_assert(!valid<ListedStages>);
static_assert(!valid<ListedBundle, Config, Logger>);

// A declaration of the wrong kind (WrongDeclaration).
struct WrongDependencies {
    using dependencies = keel::after<Config>;
};
struct WrongOrdering {
    using ordering = keel::uses<Config>;
};
struct WrongProvides : Storage {
    using provides = Storage;
};
struct WrongLifecycle {
    using lifecycle = keel::start_stop;
};
static_assert(!valid<Config, WrongDependencies>);
static_assert(!valid<Config, WrongOrdering>);
static_assert(!valid<WrongProvides>);
static_assert(!valid<WrongLifecycle>);

// Missing dependency.
static_assert(!valid<Logger, Server>);
static_assert(!valid<Server>);

// Interfaces: missing, ambiguous, mixed, not derived, undeclared provider or subclass.
struct DiskStorage : Storage {
    using provides = keel::implements<Storage>;
};
struct MemoryStorage : Storage {
    using provides = keel::implements<Storage>;
};
struct UsesStorage : Uses<Storage> {
    using Uses::Uses;
};
struct MaybeStorage : Uses<keel::optional<Storage>> {
    using Uses::Uses;
};
using AfterStorage = After<Storage>;
using AfterAllStorage = After<keel::all<Storage>>;
struct NotStorage {
    using provides = keel::implements<Storage>;
};
struct StorageReader : Storage {};
struct StorageWriter : Storage {};
struct AmbiguousDisk : StorageReader, StorageWriter {  // a Storage& to it would be ambiguous
    using provides = keel::implements<Storage>;
};
class PrivateStorage : Storage {
public:
    using provides = keel::implements<Storage>;
};
struct UndeclaredStorage : Storage {};

static_assert(valid<UsesStorage, DiskStorage>);
static_assert(valid<MaybeStorage>);                                 // absent optional
static_assert(valid<AfterStorage, DiskStorage>);
static_assert(valid<AfterStorage>);                                 // absent ordering
static_assert(!valid<AfterStorage, DiskStorage, MemoryStorage>);    // after which one?
static_assert(valid<AfterAllStorage, DiskStorage, MemoryStorage>);  // after both
static_assert(valid<AfterAllStorage>);                              // none is fine
static_assert(valid<DiskStorage, MemoryStorage>);                   // nothing needs one
static_assert(!valid<UsesStorage>);
static_assert(!valid<UsesStorage, DiskStorage, MemoryStorage>);
static_assert(!valid<MaybeStorage, DiskStorage, MemoryStorage>);
static_assert(!valid<UsesStorage, NotStorage>);
static_assert(!valid<AfterStorage, NotStorage>);
static_assert(!valid<UsesStorage, AmbiguousDisk>);
static_assert(!valid<UsesStorage, PrivateStorage>);
static_assert(!valid<MaybeStorage, PrivateStorage>);
static_assert(!valid<UsesStorage, DiskStorage, PrivateStorage>);
// keel::implements<Storage> requires deriving from Storage publicly, even if nothing needs one.
static_assert(!valid<NotStorage>);
static_assert(!valid<PrivateStorage>);
static_assert(!keel::component<NotStorage>);
static_assert(!valid<UsesStorage, UndeclaredStorage>);
static_assert(!valid<MaybeStorage, UndeclaredStorage>);
static_assert(!valid<AfterStorage, UndeclaredStorage>);
static_assert(!valid<AfterAllStorage, DiskStorage, UndeclaredStorage>);
static_assert(!valid<AfterAllStorage, NotStorage>);

struct Clock {};
struct FakeClock : Clock {};
struct UsesClock : Uses<Clock> {
    using Uses::Uses;
};
struct SelfProvidingClock {
    using provides = keel::implements<SelfProvidingClock>;
};
struct FakeSelfProvidingClock : SelfProvidingClock {};
struct UsesSelfProvidingClock : Uses<SelfProvidingClock> {
    using Uses::Uses;
};
static_assert(!valid<UsesClock, FakeClock>);
static_assert(valid<UsesSelfProvidingClock, FakeSelfProvidingClock>);

// Choices: an option exists only when picked; keel::boot<...> holds what the choices read.
struct BootConfig {};
using Boot = keel::boot<BootConfig>;
struct RedisCache : Cache {
    using provides = keel::implements<Cache>;
};
struct MemoryCache : Cache {
    using provides = keel::implements<Cache>;
};
struct PlainCache : Cache {
    using provides = keel::implements<Cache>;
};
struct UsesCache : Uses<Cache> {
    using Uses::Uses;
};
using AfterCache = After<Cache>;
struct MaybeCache : Uses<keel::optional<Cache>> {
    using Uses::Uses;
};
struct AnyCaches : Uses<keel::optional<keel::all<Cache>>> {
    using Uses::Uses;
};
struct AllCaches : Uses<keel::all<Cache>> {
    using Uses::Uses;
};
struct CacheChoice : keel::choice<RedisCache, MemoryCache> {
    static selection choose(const BootConfig&);
};
struct MaybeRedis : keel::choice<RedisCache, keel::none> {
    static selection choose(const BootConfig&);
};
static_assert(valid<Boot, UsesCache, CacheChoice>);  // one Cache in every run
static_assert(valid<Boot, MaybeCache, CacheChoice>);
static_assert(valid<Boot, AnyCaches, CacheChoice>);
static_assert(valid<Boot, AllCaches, CacheChoice>);
static_assert(valid<Boot, AfterCache, CacheChoice>);
static_assert(!valid<Boot, UsesCache, MaybeRedis>);  // not in every run
static_assert(valid<Boot, MaybeCache, MaybeRedis>);
static_assert(!valid<Boot, AllCaches, MaybeRedis>);
static_assert(valid<Boot, AllCaches, MaybeRedis, PlainCache>);
static_assert(!valid<Boot, UsesCache, CacheChoice, PlainCache>);  // two at once
static_assert(!valid<Boot, AfterCache, MaybeRedis, PlainCache>);
static_assert(valid<Boot, CacheChoice, PlainCache>);  // nothing needs one Cache

// A component of an option: required from outside it, or from the same option.
struct NeedsRedis : Uses<RedisCache> {
    using Uses::Uses;
};
struct MaybeRedisUser : Uses<keel::optional<RedisCache>> {
    using Uses::Uses;
};
using RedisWithUser = keel::bundle<RedisCache, NeedsRedis>;
struct BundleChoice : keel::choice<RedisWithUser, MemoryCache> {
    static selection choose(const BootConfig&);
};
struct NeedsRedisChoice : keel::choice<NeedsRedis, keel::none> {
    static selection choose(const BootConfig&);
};
static_assert(!valid<Boot, NeedsRedis, CacheChoice>);
static_assert(valid<Boot, MaybeRedisUser, CacheChoice>);
static_assert(valid<Boot, UsesCache, BundleChoice>);
static_assert(!valid<Boot, NeedsRedisChoice, CacheChoice>);  // another choice's option

// Two independent choices.
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static selection choose(const BootConfig&);
};
static_assert(valid<Boot, UsesCache, CacheChoice, UsesStorage, StorageChoice>);

// keel::boot<...>: only what choose() reads, nothing outside it, listed once. Externals count as boot.
struct BootNeedsLogger : Uses<Logger> {
    using Uses::Uses;
};
struct ByLogger : keel::choice<RedisCache, MemoryCache> {
    static selection choose(const BootNeedsLogger&);
};
struct ReadsConfig : keel::choice<RedisCache, MemoryCache> {
    static selection choose(const Config&);
};
struct NoInput : keel::choice<RedisCache, MemoryCache> {
    static selection choose();
};
static_assert(valid<keel::boot<BootNeedsLogger, Logger, Config>, ByLogger>);
static_assert(!valid<keel::boot<BootNeedsLogger>, Logger, Config, ByLogger>);  // depends on main
static_assert(!valid<keel::boot<BootConfig, Config>, CacheChoice>);            // Config not needed
static_assert(!valid<Boot, Config>);                                           // no choice
static_assert(!valid<Boot, keel::boot<>, CacheChoice>);                        // listed twice
static_assert(!valid<Boot, Config, ReadsConfig>);                              // reads outside boot
static_assert(valid<NoInput, UsesCache>);                                      // no boot needed
static_assert(valid<keel::external<Config>, ReadsConfig>);                     // reads an external
static_assert(valid<keel::external<Config>, keel::boot<BootNeedsLogger, Logger>, ByLogger>);

// choose(): one static function, returning selection, taking references.
struct NoChoose : keel::choice<RedisCache, MemoryCache> {};
struct WrongReturn : keel::choice<RedisCache, MemoryCache> {
    static int choose(const BootConfig&);
};
struct ByValue : keel::choice<RedisCache, MemoryCache> {
    static selection choose(BootConfig);
};
static_assert(!valid<Boot, NoChoose>);
static_assert(!valid<Boot, WrongReturn>);
static_assert(!valid<Boot, ByValue>);

// Options: each once, no choice inside one, not also listed.
struct Repeated : keel::choice<RedisCache, RedisCache> {
    static selection choose(const BootConfig&);
};
struct Nested : keel::choice<CacheChoice, keel::none> {
    static selection choose(const BootConfig&);
};
static_assert(!valid<Boot, Repeated>);
static_assert(!valid<Boot, Nested>);
static_assert(!valid<Boot, CacheChoice, RedisCache>);

// Invalid entries.
struct ConstOptional : Uses<keel::optional<const Config>> {
    using Uses::Uses;
};
struct NestedOptional : Uses<keel::optional<keel::optional<Config>>> {
    using Uses::Uses;
};
static_assert(!valid<Config, ConstOptional>);
static_assert(!valid<Config, NestedOptional>);

// Collections.
struct DatabaseCheck : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct LeftOutCheck : HealthCheck {};
struct OptionCheck : HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct CheckChoice : keel::choice<OptionCheck, keel::none> {
    static selection choose(const BootConfig&);
};
struct AllChecks : Uses<keel::all<HealthCheck>> {
    using Uses::Uses;
};
struct AnyChecks : Uses<keel::optional<keel::all<HealthCheck>>> {
    using Uses::Uses;
};
struct MisnestedChecks : Uses<keel::all<keel::optional<HealthCheck>>> {
    using Uses::Uses;
};
static_assert(valid<AllChecks, DatabaseCheck>);
static_assert(valid<AnyChecks>);
static_assert(!valid<AllChecks>);
static_assert(!valid<AllChecks, DatabaseCheck, LeftOutCheck>);
static_assert(!valid<AnyChecks, LeftOutCheck>);
static_assert(!valid<Boot, AllChecks, CheckChoice>);
static_assert(valid<Boot, AllChecks, CheckChoice, DatabaseCheck>);
static_assert(valid<Boot, AnyChecks, CheckChoice>);
// A provider of HealthCheck that lists a collection of HealthCheck depends on itself: a cycle,
// whatever the other providers are. So does a subclass that inherits both.
struct CompositeCheck : Uses<keel::all<HealthCheck>>, HealthCheck {
    using Uses::Uses;
    using provides = keel::implements<HealthCheck>;
};
struct SubCompositeCheck : CompositeCheck {
    using CompositeCheck::CompositeCheck;
};
struct OptionalCompositeCheck : Uses<keel::optional<keel::all<HealthCheck>>>, HealthCheck {
    using Uses::Uses;
    using provides = keel::implements<HealthCheck>;
};
struct AfterCheck : After<HealthCheck>, HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
struct AfterAllCheck : After<keel::all<HealthCheck>>, HealthCheck {
    using provides = keel::implements<HealthCheck>;
};
static_assert(!valid<CompositeCheck>);
static_assert(!valid<Boot, CompositeCheck, CheckChoice>);
static_assert(!valid<Boot, CompositeCheck, CheckChoice, DatabaseCheck>);
static_assert(!valid<SubCompositeCheck, DatabaseCheck>);
static_assert(!valid<OptionalCompositeCheck>);
static_assert(!valid<AfterCheck>);
static_assert(!valid<AfterCheck, DatabaseCheck>);  // a cycle, not an ambiguity
static_assert(!valid<AfterAllCheck>);
static_assert(!valid<AfterAllCheck, DatabaseCheck>);
// The aggregator provides another interface instead.
struct HealthReport {
    virtual ~HealthReport() = default;
};
struct ReportCheck : Uses<keel::all<HealthCheck>>, HealthReport {
    using Uses::Uses;
    using provides = keel::implements<HealthReport>;
};
static_assert(valid<ReportCheck, DatabaseCheck>);
static_assert(!valid<MisnestedChecks, DatabaseCheck>);

// Cycles.
struct P;
struct Q;
struct P : Uses<Q> {
    using Uses::Uses;
};
struct Q : After<P> {};
static_assert(!valid<P, Q>);

// Types that can't be components or dependencies at all: still a plain false.
struct ReferenceEntry : Uses<Config&> {
    using Uses::Uses;
};
struct ConstEntry : Uses<const Config> {
    using Uses::Uses;
};
static_assert(!valid<Config&>);
static_assert(!valid<void() const>);
static_assert(!valid<int>);
static_assert(!valid<keel::bundle<int&>>);
static_assert(!valid<Config, ReferenceEntry>);
static_assert(!valid<Config, ConstEntry>);
static_assert(!keel::is_valid<int>);
static_assert(!keel::is_valid<keel::composition<Config>, int>);

// Members named like keel's internals don't confuse keel.
struct OwnNames : Uses<Config>, Storage {
    using Uses::Uses;
    using provides = keel::implements<Storage>;
    using Entries = int;
    using UsesDeclaration = keel::bundle<>;
    using Provides = void;
    using Stages = void;
    [[maybe_unused]] static constexpr bool writtenForKeel = false;
    [[maybe_unused]] static constexpr bool uniqueEntries = false;
};
static_assert(valid<Config, OwnNames, UsesStorage>);
static_assert(!valid<OwnNames>);  // still needs Config

// Bundles: as a dependency, or reached twice.
using Core = keel::bundle<Config, Logger>;
struct NeedsCore : Uses<Core> {
    using Uses::Uses;
};
using AfterCore = After<Core>;
struct MaybeCore : Uses<keel::optional<Core>> {
    using Uses::Uses;
};
static_assert(!valid<Core, NeedsCore>);
static_assert(!valid<Core, AfterCore>);
static_assert(!valid<Core, MaybeCore>);
static_assert(valid<Core, Server>);
static_assert(!valid<Core, Core>);
static_assert(!valid<Core, keel::bundle<Core, Server>>);
static_assert(!valid<const Core>);

// Externals: at the top level (a bundle there is expanded in place), each once, not in boot or an option.
struct ExternalOption : keel::choice<keel::external<Config>, keel::none> {
    static selection choose();
};
struct ExternalInOption : keel::choice<keel::bundle<keel::external<Config>, Logger>, keel::none> {
    static selection choose();
};
static_assert(valid<keel::external<Config>, Logger>);
static_assert(valid<keel::bundle<keel::external<Config>>, Logger>);
static_assert(!valid<keel::external<Config>, Config, Logger>);
static_assert(!valid<keel::external<Config>, keel::external<Config>, Logger>);
static_assert(!valid<keel::boot<keel::external<Config>>, Logger>);
static_assert(!valid<ExternalOption, Logger>);
static_assert(!valid<ExternalInOption>);

// Several mistakes at once.
static_assert(!valid<Server, UsesStorage, P, Q>);

// ---------------------------------------------------------------------------
// Stages: the app's lifecycle is part of the check.

struct power {
    static constexpr std::string_view name = "power";
    static void up(auto& c)
        requires requires { c.powerOn(); }
    {
        c.powerOn();
    }
    static void down(auto&) noexcept {}
};

struct Motor {
    using lifecycle = keel::stages<power>;
    void powerOn() {}
};
struct Starter {
    using lifecycle = keel::stages<keel::start_stop>;
    void start() {}
    void stop() noexcept {}
};
struct CannotStart {
    using lifecycle = keel::stages<keel::start_stop>;
};
struct ThrowingStop {
    using lifecycle = keel::stages<keel::start_stop>;
    void start() {}
    void stop() {}
};
struct Forgot : Uses<Config> {  // written for keel, could start, lists no lifecycle
    using Uses::Uses;
    void start() {}
    void stop() noexcept {}
};
struct OptedOut : Forgot {
    using Forgot::Forgot;
    using lifecycle = keel::stages<>;
};
struct PlainStarter {  // not written for keel: its start() is its own business
    void start() {}
    void stop() noexcept {}
};

template <class Lifecycle, class... Entries>
inline constexpr bool validIn = keel::is_valid<keel::composition<Entries...>, Lifecycle>;

static_assert(validIn<keel::stages<power>, Motor>);
static_assert(validIn<keel::stages<power, keel::start_stop>, Motor, Starter>);
static_assert(!validIn<keel::stages<keel::start_stop>, Motor>);  // the app lacks power
static_assert(!valid<Motor>);                                     // the default is keel::start_stop
static_assert(!valid<CannotStart>);
static_assert(!validIn<keel::stages<power>, CannotStart>);  // lists a stage the app lacks
static_assert(!valid<ThrowingStop>);
static_assert(!valid<Config, Forgot>);
static_assert(valid<Config, OptedOut>);
static_assert(validIn<keel::stages<>, Config, Forgot>);  // no stage it could do
static_assert(valid<PlainStarter>);

// ---------------------------------------------------------------------------
// Declarations from outside: a class that isn't written for keel.

struct Vendor {
    Vendor(Config&, Logger&) {}
};
struct VendorWrongParameters {
    explicit VendorWrongParameters(Config&) {}
};

}  // namespace

template <>
struct keel::dependencies<Vendor> : keel::uses<Config, Logger> {};
template <>
struct keel::dependencies<VendorWrongParameters> : keel::uses<Config, Logger> {};

namespace {

static_assert(valid<Config, Logger, Vendor>);
static_assert(!valid<Config, Vendor>);
static_assert(!valid<Config, Logger, VendorWrongParameters>);

// The reporting form: true, or the error.
static_assert(keel::require_valid<keel::composition<Config, Logger, Server>>);
static_assert(keel::require_valid<keel::composition<Core, Server>>);
static_assert(keel::require_valid<keel::composition<Motor>, keel::stages<power>>);

}  // namespace

TEST(is_valid_is_an_ordinary_constant) {
    constexpr bool production = valid<UsesStorage, DiskStorage>;
    constexpr bool broken = valid<UsesStorage>;
    CHECK(production);
    CHECK(!broken);
}

TEST(members_named_like_keels_dont_matter) {
    keel::app<keel::composition<UsesStorage, OwnNames, Config>> app;
    CHECK(&app.get<Storage>() == static_cast<Storage*>(&app.get<OwnNames>()));
}

TEST(a_class_declared_from_outside_gets_its_dependencies_as_parameters) {
    keel::app<keel::composition<Vendor, Logger, Config>> app;
    CHECK(app.find<Vendor>() != nullptr);
}

TEST(a_valid_lifecycle_runs) {
    keel::app<keel::composition<Motor, Starter>, keel::stages<power, keel::start_stop>> app;
    app.run([] {});
    CHECK(app.timings()[2].stage == "power");
}
