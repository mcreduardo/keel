#include <keel.hpp>

#include "check.hpp"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace {

std::vector<std::string> events;

template <char Name, class Uses = keel::uses<>, class Ordering = keel::after<>>
class Part {
public:
    using dependencies = Uses;
    using ordering = Ordering;
    explicit Part(dependencies) { events.push_back(std::string("+") + Name); }
    ~Part() { events.push_back(std::string("-") + Name); }
};

using Database = Part<'D'>;
using Migrations = Part<'M', keel::uses<Database>>;
using Server = Part<'S', keel::uses<>, keel::after<Migrations>>;  // never uses Migrations

template <class... Cs>
using App = keel::app<keel::composition<Cs...>>;

}  // namespace

TEST(after_orders_a_composed_component_first) {
    events.clear();
    { App<Server, Database, Migrations> app; }  // Server listed first
    CHECK((events == std::vector<std::string>{"+D", "+M", "+S", "-S", "-M", "-D"}));
}

TEST(after_an_absent_component_is_ignored) {
    events.clear();
    { App<Server, Database> app; }  // no Migrations: Server keeps its place
    CHECK((events == std::vector<std::string>{"+S", "+D", "-D", "-S"}));
}

namespace {
using Cache = Part<'C', keel::uses<Database, keel::optional<Migrations>>, keel::after<Server>>;
}  // namespace

TEST(after_combines_with_the_dependencies) {
    events.clear();
    { App<Cache, Server, Migrations, Database> app; }
    // Database (required) and Migrations (optional) before Cache; Server before Cache (Cache's
    // after<Server>) and after Migrations (Server's after<Migrations>).
    CHECK((events == std::vector<std::string>{"+D", "+M", "+S", "+C", "-C", "-S", "-M", "-D"}));
}

TEST(only_the_component_with_after_moves) {
    events.clear();
    using Logger = Part<'L'>;
    { App<Server, Logger, Database, Migrations> app; }
    // Without the after edge the order would be S, L, D, M.
    CHECK((events == std::vector<std::string>{"+L", "+D", "+M", "+S", "-S", "-M", "-D", "-L"}));
}

namespace {
using Third = Part<'3'>;
using Second = Part<'2', keel::uses<>, keel::after<Third>>;
using First = Part<'1', keel::uses<>, keel::after<Second>>;
}  // namespace

TEST(after_is_transitive) {
    events.clear();
    { App<First, Second, Third> app; }
    CHECK((events == std::vector<std::string>{"+3", "+2", "+1", "-1", "-2", "-3"}));
}

namespace {
class Never;  // declared, never defined, never composed
using Patient = Part<'P', keel::uses<>, keel::after<Never>>;
}  // namespace

TEST(after_may_name_an_incomplete_type) {
    events.clear();
    { App<Patient> app; }
    CHECK((events == std::vector<std::string>{"+P", "-P"}));
}

// ---------------------------------------------------------------------------
// after<I> on an interface: its one provider. after<all<I>>: every provider, possibly none.

namespace {

struct Sink {
    virtual ~Sink() = default;
};

template <char Name>
class SinkPart : public Part<Name>, public Sink {
public:
    using provides = keel::implements<Sink>;
    using Part<Name>::Part;
};

using FileSink = SinkPart<'F'>;
using NetSink = SinkPart<'N'>;
using Flusher = Part<'X', keel::uses<>, keel::after<Sink>>;
using Closer = Part<'Z', keel::uses<>, keel::after<keel::all<Sink>>>;

}  // namespace

TEST(after_an_interface_orders_after_its_provider) {
    events.clear();
    { App<Flusher, FileSink> app; }
    CHECK((events == std::vector<std::string>{"+F", "+X", "-X", "-F"}));
}

TEST(after_all_orders_after_every_provider) {
    events.clear();
    {
        App<Closer, FileSink, Database, NetSink> app;
        CHECK((app.init_order() == std::array<std::string_view, 4>{keel::type_name<FileSink>(),
                                                                   keel::type_name<Database>(),
                                                                   keel::type_name<NetSink>(),
                                                                   keel::type_name<Closer>()}));
    }
    CHECK((events == std::vector<std::string>{"+F", "+D", "+N", "+Z", "-Z", "-N", "-D", "-F"}));
}

TEST(after_all_without_a_provider_is_ignored) {
    events.clear();
    { App<Closer, Database> app; }
    CHECK((events == std::vector<std::string>{"+Z", "+D", "-D", "-Z"}));
}

namespace {

// A choice: which sink exists is known only at run time, so after<Sink> comes after either.
using LocalSink = SinkPart<'L'>;
using RemoteSink = SinkPart<'R'>;

struct SinkChoice : keel::choice<LocalSink, RemoteSink> {
    static selection choose() { return select<RemoteSink>(); }
};

}  // namespace

TEST(after_an_interface_of_options_orders_after_the_one_picked) {
    events.clear();
    { App<Flusher, SinkChoice> app; }
    CHECK((events == std::vector<std::string>{"+R", "+X", "-X", "-R"}));
}
