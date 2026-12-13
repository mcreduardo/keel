// compile_errors: the mistakes keel rejects at compile time, one per KEEL_ERROR value.
// Each gives exactly one error, naming the mistake and the types involved. docs/errors.md
// explains each one and its fix.
//
// Build: c++ -std=c++20 -I.. -fsyntax-only -DKEEL_ERROR=6 compile_errors.cpp   (1..49)
// Without KEEL_ERROR it compiles and does nothing.
//
//   The composition                  Interfaces and collections
//     1 NotAComponent                  10 NotDerivedFromInterface
//     2 DuplicateComponent             12 AmbiguousDependency
//     3 AbstractComponent              13 UndeclaredProvider
//     4 EmptyComposition               14 MissingProvider
//     5 DuplicateBundle
//                                    Inside a constructor
//   A component's declarations         15 get<T>() on an undeclared T
//     6 MissingDependency              16 get<T>() on keel::optional<T>
//     7 DependencyCycle                18 find<T>() on a required T
//     8 InvalidDependency              19 all<I>() on a required I
//     9 DuplicateDependency
//    11 WrongDeclaration             Stages
//    17 keel::after<T> in uses<...>    20 CannotDoStage
//    39 ConstructorMismatch            40 StageNotInApp
//    42 ThrowingDestructor             41 UndeclaredLifecycle
//    45 PrivateDeclaration             47 DuplicateStage
//                                      48 NotAStage
//
//   The app                          Boot and choices
//    21 NotInApp                       29 NotInEveryRun
//    22 AmbiguousInterface             30 BootDependsOnMain
//    23 RunTargetNotComposed           31 BootNotNeeded
//    24 RunTargetAmbiguous             32 BootListedTwice
//    25 RunTargetNotCallable           33 BadChoose
//    26 RunNotCallable                 34 ChooseReadsOutsideBoot
//    27 NotAnApp                       35 InvalidOption
//    43 OwnThreadNotComposed           36 ListedAndOption
//    44 an external not passed         37 RunTargetNotInEveryRun
//                                      38 select<X>() with X not an option
//                                      46 MisplacedChoice
//                                      49 EmptyChoice
//   Guards
//    28 require_valid (reports the mistake itself)

#include "keel.hpp"

// Shared by the cases below.
class Config {};
class Logger {
public:
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies) {}
};

struct Storage {  // an interface
    virtual ~Storage() = default;
};
class DiskStorage : public Storage {
public:
    using provides = keel::implements<Storage>;
};
class MemoryStorage : public Storage {
public:
    using provides = keel::implements<Storage>;
};

#if KEEL_ERROR == 1  // a type in the composition that isn't defined here (a missing #include)
class Settings;
void mistake() { keel::app<keel::composition<Settings, Config>> app; }

#elif KEEL_ERROR == 2  // a component listed twice (here through two bundles)
using Core = keel::bundle<Config, Logger>;
using Diagnostics = keel::bundle<Logger>;
void mistake() { keel::app<keel::composition<Core, Diagnostics>> app; }

#elif KEEL_ERROR == 3  // a component with a pure virtual function
class Sink {
public:
    virtual ~Sink() = default;
    virtual void write() = 0;
};
void mistake() { keel::app<keel::composition<Sink>> app; }

#elif KEEL_ERROR == 4  // nothing to compose
void mistake() { keel::app<keel::composition<keel::bundle<>>> app; }

#elif KEEL_ERROR == 5  // a bundle reached twice
using Core = keel::bundle<Config, Logger>;
using Service = keel::bundle<Core, DiskStorage>;
void mistake() { keel::app<keel::composition<Core, Service>> app; }

#elif KEEL_ERROR == 6  // a required dependency that isn't composed
class Server {
public:
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies) {}
};
void mistake() { keel::app<keel::composition<Server, Config>> app; }  // no Logger

#elif KEEL_ERROR == 7  // a dependency cycle (Outside only depends on it, and isn't named)
class Q;
class R;
class P {
public:
    using dependencies = keel::uses<Q>;
    explicit P(dependencies) {}
};
class Q {
public:
    using dependencies = keel::uses<R>;
    explicit Q(dependencies) {}
};
class R {
public:
    using dependencies = keel::uses<P>;
    explicit R(dependencies) {}
};
class Outside {
public:
    using dependencies = keel::uses<P>;
    explicit Outside(dependencies) {}
};
void mistake() { keel::app<keel::composition<Outside, P, Q, R>> app; }

#elif KEEL_ERROR == 8  // an entry that can never match a component
class Metrics {};
class Server {
public:
    using dependencies = keel::uses<keel::optional<const Metrics>>;
    explicit Server(dependencies) {}
};
void mistake() { keel::app<keel::composition<Server, Metrics>> app; }

#elif KEEL_ERROR == 9  // the same type twice (T and keel::optional<T>)
class Server {
public:
    using dependencies = keel::uses<Logger, keel::optional<Logger>>;
    explicit Server(dependencies) {}
};
void mistake() { keel::app<keel::composition<Server, Logger, Config>> app; }

#elif KEEL_ERROR == 10  // keel::implements<I> without deriving from I
class Archive {
public:
    using provides = keel::implements<Storage>;
};
class Service {
public:
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies) {}
};
void mistake() { keel::app<keel::composition<Service, Archive>> app; }

#elif KEEL_ERROR == 11  // a declaration of the wrong kind (the interface itself, not keel::implements<...>)
class S3Storage : public Storage {
public:
    using provides = Storage;
};
void mistake() { keel::app<keel::composition<S3Storage>> app; }

#elif KEEL_ERROR == 12  // two providers for a dependency on one Storage
class Service {
public:
    using dependencies = keel::uses<Storage>;
    explicit Service(dependencies) {}
};
void mistake() { keel::app<keel::composition<Service, DiskStorage, MemoryStorage>> app; }

#elif KEEL_ERROR == 13  // derives from the interface, forgot `using provides = keel::implements<I>;`
struct Metrics {
    virtual ~Metrics() = default;
};
class PrometheusMetrics : public Metrics {};
class Server {
public:
    using dependencies = keel::uses<Metrics>;
    explicit Server(dependencies) {}
};
void mistake() { keel::app<keel::composition<Server, PrometheusMetrics>> app; }

#elif KEEL_ERROR == 14  // keel::all<I> with no provider
struct HealthCheck {
    virtual ~HealthCheck() = default;
};
class HealthEndpoint {
public:
    using dependencies = keel::uses<keel::all<HealthCheck>>;
    explicit HealthEndpoint(dependencies) {}
};
void mistake() { keel::app<keel::composition<HealthEndpoint>> app; }

#elif KEEL_ERROR == 15  // get<T>() for a T the declaration doesn't name
class Server {
public:
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies d) { d.get<Config>(); }
};

#elif KEEL_ERROR == 16  // get<T>() for an optional dependency
class Server {
public:
    using dependencies = keel::uses<keel::optional<Logger>>;
    explicit Server(dependencies d) { d.get<Logger>(); }
};

#elif KEEL_ERROR == 17  // keel::after<T> inside keel::uses<...>: ordering has its own declaration
class Server {
public:
    using dependencies = keel::uses<Config, keel::after<Logger>>;
    explicit Server(dependencies) {}
};
void mistake() { keel::app<keel::composition<Server, Logger, Config>> app; }

#elif KEEL_ERROR == 18  // find<T>() for a required dependency
class Server {
public:
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies d) { d.find<Logger>(); }
};

#elif KEEL_ERROR == 19  // all<I>() on a required I (one provider)
class Inventory {
public:
    using dependencies = keel::uses<Storage>;
    explicit Inventory(dependencies d) { d.all<Storage>(); }
};

#elif KEEL_ERROR == 20  // stop() must be noexcept
class Server {
public:
    using lifecycle = keel::stages<keel::start_stop>;
    void start() {}
    void stop() {}
};
void mistake() { keel::app<keel::composition<Server>> app; }

#elif KEEL_ERROR == 21  // the root asks for a type the app doesn't have
void mistake() {
    keel::app<keel::composition<Logger, Config>> app;
    app.get<Storage>();
}

#elif KEEL_ERROR == 22  // the root asks for an interface with two providers
void mistake() {
    keel::app<keel::composition<DiskStorage, MemoryStorage>> app;
    app.get<Storage>();
}

#elif KEEL_ERROR == 23  // run(&C::f) on a C that isn't composed
class Cli {
public:
    int execute() { return 0; }
};
void mistake() {
    keel::app<keel::composition<Logger, Config>> app;
    app.run(&Cli::execute);
}

#elif KEEL_ERROR == 24  // run(&I::f) on an interface with two providers
struct Shell {
    virtual ~Shell() = default;
    virtual int serve() = 0;
};
class Terminal : public Shell {
public:
    using provides = keel::implements<Shell>;
    int serve() override { return 0; }
};
class Console : public Shell {
public:
    using provides = keel::implements<Shell>;
    int serve() override { return 0; }
};
void mistake() {
    keel::app<keel::composition<Terminal, Console>> app;
    app.run(&Shell::serve);
}

#elif KEEL_ERROR == 25  // run(&C::f) with an f that needs arguments
class Cli {
public:
    int execute(int verbosity) { return verbosity; }
};
void mistake() {
    keel::app<keel::composition<Cli>> app;
    app.run(&Cli::execute);
}

#elif KEEL_ERROR == 26  // run(fn) with an fn that takes something other than the app
void mistake() {
    keel::app<keel::composition<Logger, Config>> app;
    app.run([](int exitCode) { return exitCode; });
}

#elif KEEL_ERROR == 27  // keel::run<T> with a T that isn't a keel::app
void mistake() { keel::run<Logger>([] { return 0; }); }

#elif KEEL_ERROR == 28  // a guard in a header: the error is the mistake itself
class Server {
public:
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies) {}
};
static_assert(keel::require_valid<keel::composition<Server, Config>>);

#elif KEEL_ERROR == 29  // a required dependency that only exists when an option is selected
class Uplink {
public:
    using dependencies = keel::uses<Config>;
    explicit Uplink(dependencies) {}
};
struct UplinkChoice : keel::choice<Uplink, keel::none> {
    static selection choose(const Config&);
};
class Dashboard {
public:
    using dependencies = keel::uses<Uplink>;  // keel::optional<Uplink> is fine
    explicit Dashboard(dependencies) {}
};
void mistake() { keel::app<keel::composition<keel::boot<Config>, Dashboard, UplinkChoice>> app; }

#elif KEEL_ERROR == 30  // a component of keel::boot<...> that depends on one outside it
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static selection choose(const Logger&);
};
void mistake() { keel::app<keel::composition<keel::boot<Logger>, Config, StorageChoice>> app; }  // Config isn't boot

#elif KEEL_ERROR == 31  // a component in keel::boot<...> that no choose() reads
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static selection choose(const Config&);
};
void mistake() { keel::app<keel::composition<keel::boot<Config, Logger>, StorageChoice>> app; }  // Logger

#elif KEEL_ERROR == 32  // keel::boot<...> listed twice
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static selection choose(const Config&, const Logger&);
};
void mistake() { keel::app<keel::composition<keel::boot<Config>, keel::boot<Logger>, StorageChoice>> app; }

#elif KEEL_ERROR == 33  // a choice without `static selection choose(...)`
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static bool choose(const Config&);  // must return selection
};
void mistake() { keel::app<keel::composition<keel::boot<Config>, StorageChoice>> app; }

#elif KEEL_ERROR == 34  // choose() reads a component outside keel::boot<...>
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static selection choose(const Config&, const Logger&);
};
void mistake() { keel::app<keel::composition<keel::boot<Config>, Logger, StorageChoice>> app; }

#elif KEEL_ERROR == 35  // the same option twice
struct StorageChoice : keel::choice<DiskStorage, DiskStorage> {
    static selection choose(const Config&);
};
void mistake() { keel::app<keel::composition<keel::boot<Config>, StorageChoice>> app; }

#elif KEEL_ERROR == 36  // a component in an option and in the main list
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static selection choose(const Config&);
};
void mistake() { keel::app<keel::composition<keel::boot<Config>, StorageChoice, DiskStorage>> app; }

#elif KEEL_ERROR == 37  // run(&C::f) on a component that only exists when an option is selected
class Uplink {
public:
    int send() { return 0; }
};
struct UplinkChoice : keel::choice<Uplink, keel::none> {
    static selection choose(const Config&);
};
void mistake() {
    keel::app<keel::composition<keel::boot<Config>, UplinkChoice>> app;
    app.run(&Uplink::send);
}

#elif KEEL_ERROR == 38  // select<X>() with an X that isn't one of the options
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static selection choose(const Config&) { return select<Logger>(); }
};

#elif KEEL_ERROR == 39  // declares its dependencies, but the constructor doesn't take them
class Server {
public:
    using dependencies = keel::uses<Logger>;
    Server() = default;
};
void mistake() { keel::app<keel::composition<Server, Logger, Config>> app; }

#elif KEEL_ERROR == 40  // a component's stage that the app doesn't have
struct homing {
    static constexpr std::string_view name = "homing";
    static void up(auto& c) { c.home(); }
    static void down(auto& c) noexcept { c.park(); }
};
class Gantry {
public:
    using lifecycle = keel::stages<homing>;
    void home() {}
    void park() noexcept {}
};
void mistake() { keel::app<keel::composition<Gantry>> app; }  // the app has keel::start_stop only

#elif KEEL_ERROR == 41  // start() and stop() that keel would never call: no lifecycle declared
class Server {
public:
    using dependencies = keel::uses<Logger>;
    explicit Server(dependencies) {}
    void start() {}
    void stop() noexcept {}
};
void mistake() { keel::app<keel::composition<Server, Logger, Config>> app; }

#elif KEEL_ERROR == 42  // a destructor that may throw
class Server {
public:
    ~Server() noexcept(false) {}
};
void mistake() { keel::app<keel::composition<Server>> app; }

#elif KEEL_ERROR == 43  // keel::own_thread<C> with a C that isn't composed
class Database {};
using Parts = keel::composition<Logger, Config>;
void mistake() { keel::app<Parts, keel::stages<keel::start_stop>, keel::own_thread<Database>> app; }

#elif KEEL_ERROR == 44  // a keel::external<T> the app's constructor isn't given
struct CliArgs {};
void mistake() { keel::app<keel::composition<keel::external<CliArgs>, Logger, Config>> app; }

#elif KEEL_ERROR == 45  // a declaration keel can't read: private, the default in a class
class Server {
    using dependencies = keel::uses<Logger>;

public:
    explicit Server(dependencies) {}
};
void mistake() { keel::app<keel::composition<Server, Logger, Config>> app; }

#elif KEEL_ERROR == 46  // a choice inside an option of another choice: choices don't nest
struct StorageChoice : keel::choice<DiskStorage, MemoryStorage> {
    static selection choose(const Config&);
};
struct StorageOrNone : keel::choice<keel::bundle<StorageChoice>, keel::none> {
    static selection choose(const Config&);
};
void mistake() { keel::app<keel::composition<keel::boot<Config>, StorageOrNone>> app; }

#elif KEEL_ERROR == 47  // the app lists a stage twice
using Twice = keel::stages<keel::start_stop, keel::start_stop>;
void mistake() { keel::app<keel::composition<Logger, Config>, Twice> app; }

#elif KEEL_ERROR == 48  // a type in the app's stages that isn't a stage (no name)
using Lifecycle = keel::stages<keel::start_stop, Logger>;
void mistake() { keel::app<keel::composition<Logger, Config>, Lifecycle> app; }

#elif KEEL_ERROR == 49  // a choice with no options
struct StorageChoice : keel::choice<> {
    static selection choose(const Config&);
};
void mistake() { keel::app<keel::composition<keel::boot<Config>, StorageChoice>> app; }

#endif

int main() {}
