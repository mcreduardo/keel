// compile_errors: the mistakes keel rejects at compile time, one per KEEL_ERROR value.
// Each gives exactly one error, naming the mistake and the types involved. docs/errors.md
// explains each one and its fix.
//
// Build: c++ -std=c++20 -I.. -fsyntax-only -DKEEL_ERROR=6 compile_errors.cpp   (1..38)
// Without KEEL_ERROR it compiles and does nothing.
//
//   The compose<...> list            Interfaces and collections
//     1 NotAComponent                  10 NotDerivedFromInterface
//     2 DuplicateComponent             11 InaccessibleBase
//     3 AbstractComponent              12 AmbiguousDependency
//     4 EmptyComposition               13 UndeclaredProvider
//     5 DuplicateBundle                14 MissingProvider
//
//   A component's list               Inside a component
//     6 MissingDependency              15 getComponent<T>() on an undeclared T
//     7 DependencyCycle                16 getComponent<T>() on keel::Optional<T>
//     8 InvalidDependency              17 getComponent<T>() on keel::After<T>
//     9 a dependency listed twice      18 findComponent<T>() on a required T
//                                      19 getAll<I>() on a required I
//   The composition root               20 stop() without noexcept
//    21 NotInApp
//    22 AmbiguousInterface           Boot and choices
//    23 RunTargetNotComposed           29 NotInEveryRun
//    24 RunTargetAmbiguous             30 BootDependsOnMain
//    25 RunTargetNotCallable           31 BootNotNeeded
//    26 RunNotCallable                 32 BootListedTwice
//    27 NotAnApp                       33 BadChoose
//                                      34 ChooseReadsOutsideBoot
//   Guards                             35 InvalidOption
//    28 requireValid (reports the      36 ListedAndOption
//       mistake itself)                37 RunTargetNotInEveryRun
//                                      38 pick<X>() with X not an option

#include "keel.hpp"

// Shared by the cases below.
class Config : public keel::Component<> {};
class Logger : public keel::Component<Config> {};

struct Storage {  // an interface
    virtual ~Storage() = default;
};
class DiskStorage : public keel::Component<>, public keel::Provides<Storage>, public Storage {};
class MemoryStorage : public keel::Component<>, public keel::Provides<Storage>, public Storage {};

#if KEEL_ERROR == 1  // a type in compose<...> that isn't a component
struct Settings {};
void mistake() { keel::compose<Settings, Config>(); }

#elif KEEL_ERROR == 2  // a component listed twice (here through two bundles)
using Core = keel::Bundle<Config, Logger>;
using Diagnostics = keel::Bundle<Logger>;
void mistake() { keel::compose<Core, Diagnostics>(); }

#elif KEEL_ERROR == 3  // a component with a pure virtual function
class Sink : public keel::Component<> {
public:
    virtual void write() = 0;
};
void mistake() { keel::compose<Sink>(); }

#elif KEEL_ERROR == 4  // nothing to compose
void mistake() { keel::compose<keel::Bundle<>>(); }

#elif KEEL_ERROR == 5  // a bundle reached twice
using Core = keel::Bundle<Config, Logger>;
using Service = keel::Bundle<Core, DiskStorage>;
void mistake() { keel::compose<Core, Service>(); }

#elif KEEL_ERROR == 6  // a required dependency that isn't composed
class Server : public keel::Component<Logger> {};
void mistake() { keel::compose<Server, Config>(); }  // no Logger

#elif KEEL_ERROR == 7  // a dependency cycle (Outside only depends on it, and isn't named)
class Q;
class R;
class P : public keel::Component<Q> {};
class Q : public keel::Component<R> {};
class R : public keel::Component<P> {};
class Outside : public keel::Component<P> {};
void mistake() { keel::compose<Outside, P, Q, R>(); }

#elif KEEL_ERROR == 8  // an entry that can never match a component
class Metrics : public keel::Component<> {};
class Server : public keel::Component<keel::Optional<const Metrics>> {};
void mistake() { keel::compose<Server, Metrics>(); }

#elif KEEL_ERROR == 9  // the same type twice in one list (T and keel::Optional<T>)
class Server : public keel::Component<Logger, keel::Optional<Logger>> {};
void mistake() { keel::compose<Server, Logger, Config>(); }

#elif KEEL_ERROR == 10  // keel::Provides<I> without deriving from I
class Archive : public keel::Component<>, public keel::Provides<Storage> {};
class Service : public keel::Component<Storage> {};
void mistake() { keel::compose<Service, Archive>(); }

#elif KEEL_ERROR == 11  // keel::Provides<I> as a private base (the default for a class)
class S3Storage : public keel::Component<>, keel::Provides<Storage>, public Storage {};
class Service : public keel::Component<Storage> {};
void mistake() { keel::compose<Service, S3Storage>(); }

#elif KEEL_ERROR == 12  // two providers for a dependency on one Storage
class Service : public keel::Component<Storage> {};
void mistake() { keel::compose<Service, DiskStorage, MemoryStorage>(); }

#elif KEEL_ERROR == 13  // derives from the interface, forgot keel::Provides<I>
struct Metrics {
    virtual ~Metrics() = default;
};
class PrometheusMetrics : public keel::Component<>, public Metrics {};
class Server : public keel::Component<Metrics> {};
void mistake() { keel::compose<Server, PrometheusMetrics>(); }

#elif KEEL_ERROR == 14  // keel::All<I> with no provider
struct HealthCheck {
    virtual ~HealthCheck() = default;
};
class HealthEndpoint : public keel::Component<keel::All<HealthCheck>> {};
void mistake() { keel::compose<HealthEndpoint>(); }

#elif KEEL_ERROR == 15  // getComponent<T>() for a T the list doesn't name
class Server : public keel::Component<Logger> {
    void init() override { getComponent<Config>(); }
};

#elif KEEL_ERROR == 16  // getComponent<T>() for an optional dependency
class Server : public keel::Component<keel::Optional<Logger>> {
    void init() override { getComponent<Logger>(); }
};

#elif KEEL_ERROR == 17  // getComponent<T>() for an ordering-only dependency
class Server : public keel::Component<keel::After<Logger>> {
    void init() override { getComponent<Logger>(); }
};

#elif KEEL_ERROR == 18  // findComponent<T>() for a required dependency
class Server : public keel::Component<Logger> {
    void init() override { findComponent<Logger>(); }
};

#elif KEEL_ERROR == 19  // getAll<I>() on a required I (one provider)
class Inventory : public keel::Component<Storage> {
    void init() override { getAll<Storage>(); }
};

#elif KEEL_ERROR == 20  // stop() and deinit() must be noexcept
class Server : public keel::Component<> {
    void stop() override {}
};

#elif KEEL_ERROR == 21  // the root asks for a type the App doesn't have
void mistake() {
    auto app = keel::compose<Logger, Config>();
    app.getComponent<Storage>();
}

#elif KEEL_ERROR == 22  // the root asks for an interface with two providers
void mistake() {
    auto app = keel::compose<DiskStorage, MemoryStorage>();
    app.getComponent<Storage>();
}

#elif KEEL_ERROR == 23  // run(&C::f) on a C that isn't composed
class Cli : public keel::Component<> {
public:
    int execute() { return 0; }
};
void mistake() {
    auto app = keel::compose<Logger, Config>();
    app.run(&Cli::execute);
}

#elif KEEL_ERROR == 24  // run(&I::f) on an interface with two providers
struct Shell {
    virtual ~Shell() = default;
    virtual int serve() = 0;
};
class Terminal : public keel::Component<>, public keel::Provides<Shell>, public Shell {
public:
    int serve() override { return 0; }
};
class Console : public keel::Component<>, public keel::Provides<Shell>, public Shell {
public:
    int serve() override { return 0; }
};
void mistake() {
    auto app = keel::compose<Terminal, Console>();
    app.run(&Shell::serve);
}

#elif KEEL_ERROR == 25  // run(&C::f) with an f that needs arguments
class Cli : public keel::Component<> {
public:
    int execute(int verbosity) { return verbosity; }
};
void mistake() {
    auto app = keel::compose<Cli>();
    app.run(&Cli::execute);
}

#elif KEEL_ERROR == 26  // run(fn) with an fn that takes something other than the App
void mistake() {
    auto app = keel::compose<Logger, Config>();
    app.run([](int exitCode) { return exitCode; });
}

#elif KEEL_ERROR == 27  // keel::run<T> with a T that isn't a keel::App
void mistake() { keel::run<Logger>([] { return 0; }); }

#elif KEEL_ERROR == 28  // a guard in a header: the error is the mistake itself
class Server : public keel::Component<Logger> {};
static_assert(keel::requireValid<Server, Config>);

#elif KEEL_ERROR == 29  // a required dependency that only exists when an option is picked
class Uplink : public keel::Component<Config> {};
struct UplinkChoice : keel::Choice<Uplink, keel::None> {
    static Pick choose(const Config&);
};
class Dashboard : public keel::Component<Uplink> {};  // keel::Optional<Uplink> is fine
void mistake() { keel::compose<keel::Boot<Config>, Dashboard, UplinkChoice>(); }

#elif KEEL_ERROR == 30  // a component of keel::Boot<...> that depends on one outside it
struct StorageChoice : keel::Choice<DiskStorage, MemoryStorage> {
    static Pick choose(const Logger&);
};
void mistake() { keel::compose<keel::Boot<Logger>, Config, StorageChoice>(); }  // Config isn't boot

#elif KEEL_ERROR == 31  // a component in keel::Boot<...> that no choose() reads
struct StorageChoice : keel::Choice<DiskStorage, MemoryStorage> {
    static Pick choose(const Config&);
};
void mistake() { keel::compose<keel::Boot<Config, Logger>, StorageChoice>(); }  // Logger

#elif KEEL_ERROR == 32  // keel::Boot<...> listed twice
struct StorageChoice : keel::Choice<DiskStorage, MemoryStorage> {
    static Pick choose(const Config&, const Logger&);
};
void mistake() { keel::compose<keel::Boot<Config>, keel::Boot<Logger>, StorageChoice>(); }

#elif KEEL_ERROR == 33  // a choice without `static Pick choose(...)`
struct StorageChoice : keel::Choice<DiskStorage, MemoryStorage> {
    static bool choose(const Config&);  // must return Pick
};
void mistake() { keel::compose<keel::Boot<Config>, StorageChoice>(); }

#elif KEEL_ERROR == 34  // choose() reads a component outside keel::Boot<...>
struct StorageChoice : keel::Choice<DiskStorage, MemoryStorage> {
    static Pick choose(const Config&, const Logger&);
};
void mistake() { keel::compose<keel::Boot<Config>, Logger, StorageChoice>(); }

#elif KEEL_ERROR == 35  // the same option twice
struct StorageChoice : keel::Choice<DiskStorage, DiskStorage> {
    static Pick choose(const Config&);
};
void mistake() { keel::compose<keel::Boot<Config>, StorageChoice>(); }

#elif KEEL_ERROR == 36  // a component in an option and in the main list
struct StorageChoice : keel::Choice<DiskStorage, MemoryStorage> {
    static Pick choose(const Config&);
};
void mistake() { keel::compose<keel::Boot<Config>, StorageChoice, DiskStorage>(); }

#elif KEEL_ERROR == 37  // run(&C::f) on a component that only exists when an option is picked
class Uplink : public keel::Component<> {
public:
    int send() { return 0; }
};
struct UplinkChoice : keel::Choice<Uplink, keel::None> {
    static Pick choose(const Config&);
};
void mistake() {
    auto app = keel::compose<keel::Boot<Config>, UplinkChoice>();
    app.run(&Uplink::send);
}

#elif KEEL_ERROR == 38  // pick<X>() with an X that isn't one of the options
struct StorageChoice : keel::Choice<DiskStorage, MemoryStorage> {
    static Pick choose(const Config&) { return pick<Logger>(); }
};

#endif

int main() {}
