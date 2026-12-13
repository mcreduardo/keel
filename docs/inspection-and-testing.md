# Inspecting and testing

[keel](../README.md) › docs › Inspecting and testing

## Checking compositions: `require_valid` and `is_valid`

Two compile-time checks of a composition, without constructing anything:

```cpp
using Core = keel::bundle<Config, Logger>;

static_assert(keel::require_valid<keel::composition<Core, Postgres, HttpServer>>);      // production
static_assert(keel::require_valid<keel::composition<Core, FakeDatabase, HttpServer>>);  // the test variant
static_assert(!keel::is_valid<keel::composition<Core, HttpServer>>);                    // HttpServer needs a Database
```

- **`keel::require_valid<Composition, Lifecycle>`** is `true`, or the compile error
  `keel::app<Composition, Lifecycle>` would give, naming the mistake
  (`MissingDependency<HttpServer, Database>`). It is never `false`. Use it as a guard in
  the header next to the compositions: every variant is then checked on every build,
  including variants that no binary of the current build uses.
- **`keel::is_valid<Composition, Lifecycle>`** is a plain `constexpr bool`, never a compile
  error. Use it for compositions that must *not* compile (a test of a negative case), or to
  choose between compositions with `if constexpr`. A failing
  `static_assert(keel::is_valid<...>)` only says "static assertion failed", so for positive
  guards prefer `require_valid`.
- `Lifecycle` defaults to `keel::stages<keel::start_stop>`. A composition whose components
  take part in other stages is checked against the app's own:
  `keel::require_valid<CellParts, keel::stages<Home, keel::start_stop>>`.

Both run the checks the app runs on the composition: the components' declarations and
constructors, missing or ambiguous dependencies, cycles, boot and choices, stages. They
don't see:

- how the components read their dependencies (a `d.get<T>()` on an undeclared `T` fails
  where the component is compiled, not in the guard);
- the execution policy (`OwnThreadNotComposed`) and the externals passed to the app's
  constructor (`ExternalsMismatch`);
- the root's `get<T>()`, `find<T>()` and `run(fn)`.

**Every component must be complete where `is_valid` (or `require_valid`, or the app) first
sees it.** The answer for a type is fixed the first time keel asks: a guard on a
forward-declared component makes it "not a component" for the rest of the translation unit,
also after its definition. Put guards where the component headers are included.

## The composition as data

`Composition::result()` returns the graph as a `constexpr keel::graph<N, E>`, computed at
compile time, with no app:

- `nodes`: one `keel::node` per component and external, **in construction order**, with
  `name` (as `keel::type_name<T>()`), `boot`, `external`, and `option_of` (the name of the
  choice it is an option of, empty otherwise);
- `edges`: one `keel::edge` per dependency, from the node that declares it to the node it
  resolves to (indices into `nodes`), with its `kind`: `required`, `optional`, `after`,
  `all`, `optional_all` or `after_all`. A dependency on an interface gives an edge to each
  provider that may be built.

A test or a CI tool can check the architecture with it:

```cpp
using Parts = keel::composition<HttpServer, Postgres, Logger, Config>;

constexpr auto graph = Parts::result();
static_assert(graph.nodes[0].name == "Config");

// No component depends on HttpServer: nothing has an edge to it.
constexpr bool nothingUses(std::string_view name) {
    for (const keel::edge& e : graph.edges) {
        if (graph.nodes[e.to].name == name) return false;
    }
    return true;
}
static_assert(nothingUses(keel::type_name<HttpServer>()));
```

`result()` of a composition that isn't valid is a compile error, the same one the app would
give. It doesn't know the app's stages: a stage mistake shows up only in the app or in
`require_valid` with the app's lifecycle.

## What an app can tell you

```cpp
ServerApp::init_order();  // std::array<std::string_view, N>: names in construction order
app.timings();            // std::span<const keel::timing>: how long each step took
app.to_dot();             // std::string: the dependency graph in Graphviz DOT format
```

### The construction order

`init_order()` is a `static constexpr` function: the order is known at compile time, so a
test can check it without constructing or running anything:

```cpp
using ServerApp = keel::app<Parts>;

static_assert(ServerApp::init_order()[0] == "Config");
static_assert(ServerApp::init_order().back() == keel::type_name<HttpServer>());
```

It includes every component that may exist, the options of every choice too, with the
externals and `keel::boot<...>` first; `timings()` shows what actually ran. Construction
and each stage's `up` follow this order; `down` and destruction run in reverse.

**Names** are `keel::type_name<T>()`: the type as the compiler spells it (`Logger`,
`edge::Imu<edge::Front>`). The spelling differs between compilers, for anonymous namespaces
and template arguments for instance (Clang: `(anonymous namespace)::Logger`), so compare
with `keel::type_name<T>()` rather than a literal in portable code.

### Timings

```cpp
ServerApp app;  // constructs every component
app.run([&app] {
    for (const keel::timing& t : app.timings()) {
        std::printf("%-9s %-10.*s %-10.*s %6.3f ms%s\n", keel::to_string(t.step).data(),
                    static_cast<int>(t.component.size()), t.component.data(),
                    static_cast<int>(t.stage.size()), t.stage.data(),
                    std::chrono::duration<double, std::milli>(t.duration).count(), t.failed ? " (failed)" : "");
    }
});
```

```
construct Config                 0.004 ms
construct Logger                 0.003 ms
construct Postgres              40.016 ms
construct HttpServer             0.002 ms
up        HttpServer start_stop  0.011 ms
```

- One `keel::timing{component, step, stage, duration, failed}` per step that ran, measured
  with `std::chrono::steady_clock`, in the order the steps finished. `step` is
  `keel::step::construct`, `up`, `down` or `destroy`; `stage` is the stage's `name` for `up`
  and `down`, empty otherwise. Destructors run only once the app is being destroyed, so
  while it exists you see `construct`, `up` and `down`.
- An `up` that threw has `failed` set, followed by the rollback's steps. A constructor that
  threw leaves no app to ask.
- A choice's `choose()` isn't timed, and an option that wasn't picked has no entries.
- Recording is always on. The app's constructor reserves room for one pass through every
  step, so `run` doesn't allocate for it. Bringing stages up and down again with
  `keel::testing` may grow it, which allocates.
- The span holds the entries recorded when you called `timings()`; call it again later for
  more. A `keel::testing` step after that call may invalidate the span: call `timings()`
  again rather than keep it. Call it from the thread that drives the app. With `keel::run`,
  read it inside `fn`, which runs before the stages go down.

### The dependency graph

```cpp
std::ofstream("graph.dot") << app.to_dot();  // then: dot -Tsvg graph.dot -o graph.svg
```

One box per component, in construction order, listing the interfaces it provides
("provides I") that some component of the app depends on, "external" for an external,
"boot" for a component of `keel::boot<...>`, "option of C" for a member of an option of the
choice `C`, and "own thread" for a component listed in `keel::own_thread<...>`. One arrow
per ordering edge, from a component to the component it comes after; dependencies are drawn
to the right, so the construction order reads right to left.

- required dependencies are plain arrows;
- `optional` is dashed;
- `after` and `after<all>` are dotted, with an open head;
- `all` is bold, `optional<all>` bold and dashed;
- an arrow that resolves through an interface is labelled with the interface;
- two entries that resolve to the same component (`T`, and an interface `T` provides) give
  two arrows;
- the members of options that weren't picked are gray and marked "(not picked)"; their
  arrows are still drawn.

`examples/introspection.cpp` prints one.

## Testing a component on its own

A component written for keel needs no app to be tested. Its constructor takes its
dependencies as one value, and `keel::uses<...>` is constructible from one value per entry,
in order (`T&`, `T*` for `optional<T>`, `std::span<I* const>` for `all<I>`). Pass fakes:

```cpp
class FakeStorage : public Storage {
public:
    using provides = keel::implements<Storage>;
    void put(const std::string& key, const std::string&) override { lastKey = key; }
    std::string lastKey;
};

TEST(Service, StoresTheAnswer) {
    FakeStorage storage;
    Service service({storage, nullptr});  // keel::uses<Storage, keel::optional<Logger>>, by hand
    service.handle();
    EXPECT_EQ(storage.lastKey, "answer");
}
```

That is why it pays to depend on [interfaces](dependencies.md#interfaces-keelimplements)
at the boundaries you want to fake (storage, network, clock, hardware), or to let a concrete
component [provide itself](dependencies.md#substituting-a-subclass-for-a-component) so a
subclass can replace it. The stages are member functions: call `start()` and `stop()`
yourself if the test needs them.

## Testing with a smaller app

To test components together, with their real order and lifecycle, compose a **smaller
application**: the components under test, their real dependencies where convenient, and
fakes for the rest:

```cpp
TEST(Service, StoresTheAnswerInAnApp) {
    keel::app<keel::composition<Service, FakeStorage>> app;  // constructs both
    app.get<Service>().handle();
    EXPECT_EQ(app.get<FakeStorage>().lastKey, "answer");
}
```

The test composition is checked at compile time like any other. If `Service` gains a new
dependency, the test fails to compile and says what is missing. A component that uses
`all<I>` needs at least one provider in the test too; a one-line fake is enough
(`examples/interfaces.cpp` does this).

For an app with an execution policy that uses threads,
`App app(keel::disable_async_for_debugging, ...)` runs everything on the test's thread, in
construction order ([Execution policies](execution-policies.md#debugging-keeldisable_async_for_debugging)).

## One stage at a time: `keel::testing`

`run(fn)` brings every stage up and down. An integration test that needs to stop between
stages (home the arm, but don't start the servo loop) uses `keel::testing`:

```cpp
using Cell = keel::app<CellParts, keel::stages<Home, keel::start_stop>>;

TEST(Cell, HomesWithoutStarting) {
    Cell cell;
    keel::testing::up<Home>(cell);    // homing only: nothing starts
    EXPECT_TRUE(cell.get<Arm>().homed());
    keel::testing::down<Home>(cell);  // parks; the destructor would too
}
```

- `keel::testing::up<S>(app)` brings the stage `S` up for every component taking part in it;
  `keel::testing::down<S>(app)` brings it down.
- **Stack order is a precondition.** `up<S>` needs `S` to be the app's next stage, `down<S>`
  the last one up; otherwise they throw `keel::error`. A stage that isn't one of the app's
  is a `static_assert`.
- **Not after `run()`.** An app's stages come up once through `run`: `up<S>` after `run()`
  throws `keel::error`.
- **Strong guarantee:** if `up<S>` throws, the components that finished `S` are brought
  down for it first, so the app is as it was before the call.
- The app's destructor brings down whatever is still up.

Production code uses `run(fn)`: see [Lifecycle](lifecycle.md#running-the-app).
