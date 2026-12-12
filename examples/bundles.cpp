// bundles: named groups of components, several compositions in one program, and
// composition guards.
//
//   keel::bundle<Cs...>                  a group, listed in a composition in place of Cs...
//   keel::require_valid<Composition>     true, or the compile error the app would give
//   keel::is_valid<Composition>          true or false, never a compile error
//
// The guards sit next to the compositions, so every variant is checked on every build,
// also the ones this binary doesn't run.
//
// Build: c++ -std=c++20 -I.. bundles.cpp -o bundles     (Linux: add -pthread)
// Run:   ./bundles            the production composition
//        ./bundles --bench    the same server on an in-memory database

#include "keel.hpp"

#include <cstdio>
#include <cstring>
#include <exception>
#include <string>
#include <utility>

class Config {};

class Logger {
public:
    using dependencies = keel::uses<Config>;
    explicit Logger(dependencies) {}
    void info(const std::string& message) const { std::printf("  [info] %s\n", message.c_str()); }
};

// Provides itself, so a subclass (InMemoryDatabase) can take its place.
class Database {
public:
    using dependencies = keel::uses<Config, Logger>;
    using provides = keel::implements<Database>;
    explicit Database(dependencies d) : Database(d, "postgres") {}
    virtual ~Database() = default;
    const std::string& name() const { return name_; }

protected:
    // A subclass passes its name: a virtual call from this constructor wouldn't reach it.
    Database(dependencies d, std::string name) : name_(std::move(name)) {
        d.get<Logger>().info("connected to " + name_);
    }

private:
    std::string name_;
};

class InMemoryDatabase : public Database {
public:
    explicit InMemoryDatabase(dependencies d) : Database(d, "in-memory") {}
};

class Migrations {
public:
    using dependencies = keel::uses<Database, Logger>;
    explicit Migrations(dependencies d) { d.get<Logger>().info("schema up to date"); }
};

class Router {
public:
    using dependencies = keel::uses<Database, Logger>;
    explicit Router(dependencies) {}
};

class HttpServer {
public:
    using dependencies = keel::uses<Router, Logger>;
    using ordering = keel::after<Migrations>;
    explicit HttpServer(dependencies d) : logger_(d.get<Logger>()) {}
    int serve() {
        logger_.info("serving");
        return 0;
    }

private:
    const Logger& logger_;
};

// Groups, reused by the compositions below. A bundle may contain bundles.
using Core = keel::bundle<Config, Logger>;
using Http = keel::bundle<Router, HttpServer>;
using Persistence = keel::bundle<Database, Migrations>;

using ProductionParts = keel::composition<Core, Persistence, Http>;
using BenchParts = keel::composition<Core, InMemoryDatabase, Migrations, Http>;
using Production = keel::app<ProductionParts>;
using Bench = keel::app<BenchParts>;

// Guards: true, or the named compile error (e.g. MissingDependency<Router, Database>).
static_assert(keel::require_valid<ProductionParts>);
static_assert(keel::require_valid<BenchParts>);

// A composition that must not compile: Router needs a Database.
static_assert(!keel::is_valid<keel::composition<Core, Http>>);
// Two databases: the dependency on Database would be ambiguous.
static_assert(!keel::is_valid<keel::composition<Core, Persistence, InMemoryDatabase, Http>>);

int main(int argc, char** argv) try {
    if (argc > 1 && std::strcmp(argv[1], "--bench") == 0) {
        std::printf("== bench\n");
        return keel::run<Bench>(&HttpServer::serve);
    }
    std::printf("== production\n");
    return keel::run<Production>(&HttpServer::serve);
} catch (const std::exception& e) {
    std::fprintf(stderr, "error: %s\n", e.what());
    return 1;
}
