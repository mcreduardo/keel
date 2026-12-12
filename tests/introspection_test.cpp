// init_order(), to_dot(), composition<...>::result() and type_name<T>().
#include <keel.hpp>

#include "check.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Components in a named namespace, so that their names are the same on every compiler.
namespace intro {

template <class... Es>
struct Uses {
    using dependencies = keel::uses<Es...>;
    explicit Uses(dependencies) {}
};

template <char Name>
struct Tag {};

// The option of a choice that is never picked.
template <class Option>
struct NeverPicked : keel::choice<Option, keel::none> {
    static typename NeverPicked::selection choose() { return NeverPicked::template select<keel::none>(); }
};

struct A {};
struct B : Uses<A> {
    using Uses::Uses;
};
struct C : Uses<B> {
    using Uses::Uses;
};

}  // namespace intro

using intro::A;
using intro::B;
using intro::C;

// The order is a compile-time constant: dependencies first, the list order otherwise.
using CBA = keel::app<keel::composition<C, B, A>>;
static_assert(CBA::init_order().size() == 3);
static_assert(CBA::init_order()[0] == keel::type_name<A>());
static_assert(CBA::init_order()[1] == keel::type_name<B>());
static_assert(CBA::init_order()[2] == keel::type_name<C>());
static_assert(keel::app<keel::composition<keel::bundle<C>, keel::bundle<A, B>>>::init_order()[0] ==
              keel::type_name<A>());

TEST(init_order_names_the_components_in_construction_order) {
    CBA app;
    constexpr auto order = CBA::init_order();
    CHECK(order[0] == keel::type_name<A>());
    CHECK(order[2] == keel::type_name<C>());
    CHECK(app.init_order() == order);
}

TEST(init_order_includes_options_not_picked) {
    using Off = intro::Tag<'O'>;
    using App = keel::app<keel::composition<intro::NeverPicked<Off>, A>>;
    App app;
    CHECK(app.init_order().size() == 2);
    CHECK(app.init_order()[1] == keel::type_name<Off>());
    CHECK(app.find<Off>() == nullptr);
    CHECK(app.timings().size() == 1);  // an option not picked has no timings
}

// ---------------------------------------------------------------------------
// composition<...>::result(): the graph as data, at compile time.

namespace intro {

struct Storage {
    virtual ~Storage() = default;
};
struct Cache {
    virtual ~Cache() = default;
};
struct Check {
    virtual ~Check() = default;
};
struct Tracing;  // never composed

struct Args {};
struct Config : Uses<Args> {
    using Uses::Uses;
};
struct Disk : Uses<Config>, Storage {
    using Uses::Uses;
    using provides = keel::implements<Storage>;
};
struct Memory : Cache {
    using provides = keel::implements<Cache>;
};
struct Redis : Cache {
    using provides = keel::implements<Cache>;
};
struct CacheChoice : keel::choice<Memory, Redis> {
    static selection choose(const Config&) { return select<Memory>(); }
};
struct Migrations {};
struct Metrics {};
struct Ping : Check {
    using provides = keel::implements<Check>;
};
struct Plugins : Uses<keel::optional<keel::all<Check>>> {
    using Uses::Uses;
};
struct Server : Uses<Storage, Cache, keel::optional<Metrics>, keel::optional<Tracing>, keel::all<Check>> {
    using Uses::Uses;
    using ordering = keel::after<Migrations>;
};

using Parts = keel::composition<keel::external<Args>, Server, Plugins, Ping, CacheChoice, Disk, keel::boot<Config>,
                                Migrations, Metrics>;

}  // namespace intro

namespace {
constexpr auto graph = intro::Parts::result();

constexpr std::size_t nodeOf(std::string_view name) {
    std::size_t i = 0;
    while (i < graph.nodes.size() && graph.nodes[i].name != name) ++i;
    return i;
}
constexpr bool hasEdge(std::string_view from, std::string_view to, keel::edge_kind kind) {
    for (const keel::edge& e : graph.edges) {
        if (e.from == nodeOf(from) && e.to == nodeOf(to) && e.kind == kind) return true;
    }
    return false;
}

using keel::edge_kind;
using keel::type_name;
using namespace intro;

static_assert(graph.nodes.size() == 10);
static_assert(graph.nodes[0].name == type_name<Args>() && graph.nodes[0].external && !graph.nodes[0].boot);
static_assert(graph.nodes[1].name == type_name<Config>() && graph.nodes[1].boot && !graph.nodes[1].external);
static_assert(graph.nodes[nodeOf(type_name<Redis>())].option_of == type_name<CacheChoice>());
static_assert(graph.nodes[nodeOf(type_name<Server>())].option_of.empty());
static_assert(nodeOf(type_name<Server>()) == 9);  // last: it needs nearly everything
static_assert(graph.edges.size() == 9);
static_assert(hasEdge(type_name<Config>(), type_name<Args>(), edge_kind::required));
static_assert(hasEdge(type_name<Disk>(), type_name<Config>(), edge_kind::required));
static_assert(hasEdge(type_name<Server>(), type_name<Disk>(), edge_kind::required));
static_assert(hasEdge(type_name<Server>(), type_name<Memory>(), edge_kind::required));
static_assert(hasEdge(type_name<Server>(), type_name<Redis>(), edge_kind::required));
static_assert(hasEdge(type_name<Server>(), type_name<Metrics>(), edge_kind::optional));
static_assert(hasEdge(type_name<Server>(), type_name<Ping>(), edge_kind::all));
static_assert(hasEdge(type_name<Server>(), type_name<Migrations>(), edge_kind::after));
static_assert(hasEdge(type_name<Plugins>(), type_name<Ping>(), edge_kind::optional_all));
}  // namespace

TEST(result_is_usable_at_run_time_too) {
    std::vector<std::string> names;
    for (const keel::node& n : graph.nodes) names.push_back(std::string(n.name));
    const auto order = keel::app<intro::Parts>::init_order();
    CHECK((names == std::vector<std::string>(order.begin(), order.end())));
}

// ---------------------------------------------------------------------------
// to_dot()

namespace intro {

// The labels of a DOT text, unescaped: \n is a line break, \x is x.
std::vector<std::string> labels(const std::string& dot) {
    std::vector<std::string> out;
    const std::string start = "label=\"";
    for (std::size_t at = dot.find(start); at != std::string::npos; at = dot.find(start, at)) {
        std::string label;
        std::size_t i = at + start.size();
        for (; i < dot.size() && dot[i] != '"'; ++i) {
            if (dot[i] == '\\' && i + 1 < dot.size()) {
                ++i;
                label += dot[i] == 'n' ? '\n' : dot[i];
            } else {
                label += dot[i];
            }
        }
        out.push_back(label);
        at = i;
    }
    return out;
}

template <class T>
struct Named : Uses<T> {
    using Uses<T>::Uses;
};
template <class T>
struct Holder {};

template <std::size_t N>
struct Text {
    constexpr Text(const char (&text)[N]) {
        for (std::size_t i = 0; i < N; ++i) chars[i] = text[i];
    }
    char chars[N];
};
template <Text text>
struct Labelled {};

}  // namespace intro

TEST(to_dot_draws_components_and_edges) {
    using namespace intro;
    Args args;
    keel::app<Parts> app(args);
    // Nodes and edges in construction order; node n<i> is the i-th component of the
    // composition: the externals, keel::boot<...>, the main list, then the options.
    const std::string expected = R"dot(digraph keel {
  rankdir=LR;
  node [shape=box];
  n0 [label="intro::Args\nexternal"];
  n1 [label="intro::Config\nboot"];
  n4 [label="intro::Ping\nprovides intro::Check"];
  n3 [label="intro::Plugins"];
  n5 [label="intro::Disk\nprovides intro::Storage"];
  n6 [label="intro::Migrations"];
  n7 [label="intro::Metrics"];
  n8 [label="intro::Memory\nprovides intro::Cache\noption of intro::CacheChoice"];
  n9 [label="intro::Redis\nprovides intro::Cache\noption of intro::CacheChoice\n(not picked)", color=gray, fontcolor=gray];
  n2 [label="intro::Server"];
  n1 -> n0;
  n3 -> n4 [style="bold,dashed", label="intro::Check"];
  n5 -> n1;
  n2 -> n5 [label="intro::Storage"];
  n2 -> n8 [label="intro::Cache"];
  n2 -> n9 [label="intro::Cache"];
  n2 -> n7 [style=dashed];
  n2 -> n4 [style=bold, label="intro::Check"];
  n2 -> n6 [style=dotted, arrowhead=empty];
}
)dot";
    CHECK(app.to_dot() == expected);
}

namespace intro {

struct Gauge {
    virtual ~Gauge() = default;
};
// Provides Storage and Gauge. Reader refers only to Storage, AfterFlash only to Gauge.
struct Flash : Storage, Gauge {
    using provides = keel::implements<Storage, Gauge>;
};
struct Reader : Uses<keel::optional<Storage>> {
    using Uses::Uses;
};
struct FastFlash : Flash {};  // inherits Flash's provides
struct AfterFlash {
    using ordering = keel::after<Gauge>;  // ordering only
};

template <class... Cs>
std::string dotOf() {
    keel::app<keel::composition<Cs...>> app;
    return app.to_dot();
}

}  // namespace intro

TEST(to_dot_shows_the_interfaces_something_refers_to) {
    using namespace intro;
    // C++20 can't list a class's bases: keel only shows the interfaces the app refers to.
    CHECK((labels(dotOf<Reader, Flash>()) ==
           std::vector<std::string>{"intro::Flash\nprovides intro::Storage", "intro::Reader", "intro::Storage"}));
    CHECK((labels(dotOf<Reader, FastFlash>()) ==
           std::vector<std::string>{"intro::FastFlash\nprovides intro::Storage", "intro::Reader", "intro::Storage"}));
    CHECK((labels(dotOf<Flash>()) == std::vector<std::string>{"intro::Flash"}));
    // keel::after<Gauge> refers to Gauge too.
    CHECK((labels(dotOf<AfterFlash, Flash>()) ==
           std::vector<std::string>{"intro::Flash\nprovides intro::Gauge", "intro::AfterFlash", "intro::Gauge"}));
}

namespace intro {
struct Pong : Check {
    using provides = keel::implements<Check>;
};
struct Shutdown {
    using ordering = keel::after<keel::all<Check>>;  // ordering only
};
}  // namespace intro

TEST(to_dot_draws_after_all_like_after_to_every_provider) {
    using namespace intro;
    const std::string dot = dotOf<Shutdown, Ping, Pong>();
    CHECK(dot.find(R"(n0 -> n1 [style=dotted, arrowhead=empty, label="intro::Check"];)") != std::string::npos);
    CHECK(dot.find(R"(n0 -> n2 [style=dotted, arrowhead=empty, label="intro::Check"];)") != std::string::npos);
}

TEST(to_dot_escapes_names) {
    using namespace intro;
    using Quote = Tag<'"'>;
    using Backslash = Tag<'\\'>;
    using Nested = Named<Quote>;
    const std::string dot = dotOf<Nested, Quote, Backslash>();
    const std::string quote(keel::type_name<Quote>());
    const std::string backslash(keel::type_name<Backslash>());
    const std::string nested(keel::type_name<Nested>());
    CHECK((labels(dot) == std::vector<std::string>{quote, nested, backslash}));
    // Spelled as clang and GCC print them, if they do.
    if (quote == R"(intro::Tag<'"'>)") CHECK(dot.find(R"(label="intro::Tag<'\"'>")") != std::string::npos);
    if (backslash == R"(intro::Tag<'\\'>)") CHECK(dot.find(R"(label="intro::Tag<'\\\\'>")") != std::string::npos);
}

// Names may contain ']' and ';' (arrays, string template arguments); each name is whole.
static_assert(keel::type_name<intro::Holder<int[3]>>() != keel::type_name<intro::Holder<int[3][2]>>());
static_assert(keel::type_name<intro::Holder<int[3]>>().ends_with(">"));
static_assert(keel::type_name<intro::Labelled<"a];b">>().ends_with(">"));

TEST(names_with_brackets_are_whole) {
    using namespace intro;
    using App = keel::app<keel::composition<Holder<int[3]>, Holder<int[3][2]>, Labelled<"a];b">, Labelled<"a]">>>;
    constexpr auto order = App::init_order();
    CHECK(order[0] != order[1]);
    CHECK(order[2] != order[3]);
    for (std::string_view name : order) CHECK(name.ends_with(">"));
    App app;
    CHECK((labels(app.to_dot()) == std::vector<std::string>{std::string(order[0]), std::string(order[1]),
                                                             std::string(order[2]), std::string(order[3])}));
    // Spelled as clang prints them, if it does.
    if (order[0] == "intro::Holder<int[3]>") CHECK(order[1] == "intro::Holder<int[3][2]>");
}
