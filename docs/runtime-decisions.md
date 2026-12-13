# Decisions at runtime

[keel](../README.md) › docs › Decisions at runtime

The composition is fixed at compile time, but configuration is only known at runtime.
Three tools, from the simplest:

- [a component that creates the configured implementation](#first-choice-a-component-that-creates-the-configured-one)
  in its constructor, when the implementations need the same dependencies;
- [a different composition](composition.md#several-compositions-in-one-program), when the
  answer is known before `main()` constructs the app (a build, a product, a flag `main()`
  reads);
- [`keel::boot<...>` and `keel::choice<...>`](#keelboot-and-keelchoice-decide-before-building),
  when the implementations need different dependencies, some of which can't come up
  everywhere.

keel keeps the compile-time guarantee in all three: a component that requires something
gets it, in every configuration.

## First choice: a component that creates the configured one

When the implementations need the same dependencies, make them plain classes, and let one
component create the configured one in its constructor and forward the interface to it:

```cpp
struct Cache {
    virtual ~Cache() = default;
    virtual bool get(std::string_view key, std::string& value) = 0;
};

class RedisCache : public Cache { /* ... */ };   // plain classes, not components
class MemoryCache : public Cache { /* ... */ };

class CacheComponent : public Cache {
public:
    using dependencies = keel::uses<Config, Logger>;
    using provides = keel::implements<Cache>;

    explicit CacheComponent(dependencies d) {
        const Config& config = d.get<Config>();
        if (config.cache() == "redis") {
            impl_ = std::make_unique<RedisCache>(config.redisUrl(), d.get<Logger>());
        } else {
            impl_ = std::make_unique<MemoryCache>(config.cacheSize());
        }
    }
    bool get(std::string_view key, std::string& value) override { return impl_->get(key, value); }

private:
    std::unique_ptr<Cache> impl_;
};

class Repository {  // gets the CacheComponent
public:
    using dependencies = keel::uses<Cache>;
    explicit Repository(dependencies d);
};
```

It is ordinary C++, with nothing new to learn, and there is always exactly one `Cache`.
The trade-offs:

- The component declares the **union of the dependencies** of every implementation
  (`Logger` above, even when the memory cache doesn't use it), so they are all built in
  every configuration.
- The implementations **aren't components**: no stages of their own, no own thread, no
  timings, no box in `to_dot()`. The component forwards what they need.
- Forwarding the interface is boilerplate, one line per member function.

Use it whenever the union is cheap and can't fail. When one implementation needs something
that can't come up everywhere (a connection, a device, a certificate), use a choice.

## `keel::boot` and `keel::choice`: decide before building

A choice lists its options and decides between them, once the components it reads are
constructed. Only the option picked is built:

```cpp
using Redis = keel::bundle<RedisCache, RedisConnection>;  // an option may bring its own dependencies

struct CacheChoice : keel::choice<Redis, MemoryCache> {
    static selection choose(const Config& config) {
        if (config.cache() == "redis") return select<Redis>();
        if (config.cache() == "memory") return select<MemoryCache>();
        throw std::runtime_error("unknown cache '" + config.cache() + "'");
    }
};

class Repository {  // doesn't know there was a choice
public:
    using dependencies = keel::uses<Cache>;
    explicit Repository(dependencies d);
};

using Service = keel::app<keel::composition<keel::external<CliArgs>, keel::boot<Config>, Repository, CacheChoice, Logger>>;
```

`RedisCache` and `MemoryCache` are ordinary components that provide `Cache`, the same ones
a build-time composition would list. The complete program is
[examples/runtime_choices.cpp](../examples/runtime_choices.cpp).

### `keel::boot<...>`

- Lists the components the choices read. keel constructs them first, after the externals
  and before anything else.
- A boot component may only depend on boot components and externals (`BootDependsOnMain`).
- Everything in `keel::boot<...>` must be read by some `choose()`, directly or through its
  dependencies (`BootNotNeeded`). It is for the decisions, not for whatever should come up
  early; without a choice, it is an error.
- List it once (`BootListedTwice`). Bundles inside it are expanded.

### `keel::choice<Options...>`

- A class that derives publicly from `keel::choice<Options...>`, listed in the composition
  like a component (or inside a bundle listed there). It is not a component: keel never
  constructs it, and nothing can depend on it (`InvalidDependency`); depend on what its
  options provide. Listed twice, it is `DuplicateComponent`.
- **Choices don't nest.** A choice inside an option of another choice, or in
  `keel::boot<...>`, is `MisplacedChoice`. For a decision that depends on another, make one
  choice whose options are the combinations.
- Each option is a component, a `keel::bundle<...>` of components, or `keel::none`
  (nothing). Each option is listed once, and a choice, a `keel::boot<...>` or a
  `keel::external<T>` can't be one (`InvalidOption`). A choice has at least one option
  (`EmptyChoice`) and at most 64 (`TooManyOptions`).
- It defines one `static selection choose(const T&...)`: static, not a template, not
  overloaded, returning `selection`, each parameter a `const` reference (`BadChoose`). Its
  parameters are what the decision reads; each must be a boot component, an external, or an
  interface exactly one of them provides (`ChooseReadsOutsideBoot`). A `choose()` with no
  parameters reads nothing.
- `select<Option>()` makes the `selection`, for an option exactly as listed (the bundle, not
  one of its members); another type is a `static_assert`. A value that matches no option is
  the place to throw, with your own message.
- Several choices in one app are independent; each `choose()` is called once, in the app's
  constructor.

### What exists

**In the main list or `keel::boot<...>`, a component is always there. Inside an option, it
is there exactly when that option is picked.** A component in several options (of the same
choice or of different ones) is built once if any of them is picked. A component may not be
both in an option and listed elsewhere (`ListedAndOption`).

The compiler checks every dependency against that rule, for every run in which the
component that declares it exists. **A required dependency must be always there, in the
same option, or provided by every option of one choice:**

| A component declares | on something that is | Result |
|---|---|---|
| `T` (required) | always there, or in the same option as the component | fine |
| `T` (required) | provided by every option of one choice (`Cache` above) | fine: the one picked |
| `T` (required) | only in some options | compile error: `NotInEveryRun<C, T, Choice>` |
| `optional<T>` | only in some options | `d.find<T>()` returns `nullptr` when not picked |
| `all<I>` | providers only in some options | `NotInEveryRun`; `optional<all<I>>` may be empty |
| `optional<all<I>>`, `after<T>`, `after<all<I>>` | anywhere | only what was built |
| `T`, `optional<T>` or `after<T>` | provided by two things that can exist together | `AmbiguousDependency` |

A component inside an option may require what the same option brings: `RedisCache`
requires `RedisConnection`, and both are in `Redis`.

### What happens at runtime

The app's constructor, in an app with choices:

1. constructs `keel::boot<...>`, in dependency order;
2. calls each choice's `choose()` with the boot components and externals it reads;
3. constructs what is always there and the members of the options picked, in dependency
   order.

The stages and destruction cover both parts as one application. A failure anywhere
destroys what was constructed, boot included; a `choose()` that throws leaves nothing else
constructed, and its exception leaves the app's constructor unchanged. The
[lifecycle](lifecycle.md#failures-during-startup) is otherwise the usual one.

At the root, `app.get<T>()` throws `keel::error` for a component in an option that wasn't
picked, and `app.find<T>()` returns `nullptr`. `run(&T::f)` on a `T` that exists only in
some options doesn't compile (`RunTargetNotInEveryRun`): call it from a lambda that looks it
up first.

Introspection: `init_order()` lists every component that may exist, externals and boot
first. `timings()` has only those built. `to_dot()` marks boot components (`boot`), option
members (`option of CacheChoice`), and the members not picked, in gray (`(not picked)`).

## Turning a feature off

A feature that is off in some configurations is a choice with an empty option:

```cpp
struct TelemetryChoice : keel::choice<Telemetry, keel::none> {
    static selection choose(const Flags& flags) { return flags.telemetry ? select<Telemetry>() : select<keel::none>(); }
};

class Service {
public:
    using dependencies = keel::uses<keel::optional<Telemetry>>;
    explicit Service(dependencies d) : telemetry_(d.find<Telemetry>()) {}  // nullptr when off

private:
    Telemetry* telemetry_;
};
```

That works when nothing requires `Telemetry`. When something requires an interface the
feature provides, and "do nothing" is a correct implementation of it (drop uploads, skip
metrics), make the do-nothing one an option too:

```cpp
class NullUplink : public Uplink {
public:
    using provides = keel::implements<Uplink>;
    void send(const Sample&) override {}  // drop
};

using Online = keel::bundle<NetworkUplink, Network>;

struct UplinkChoice : keel::choice<Online, NullUplink> {
    static selection choose(const Config& config) { return config.online() ? select<Online>() : select<NullUplink>(); }
};

class Recorder {  // unchanged either way
public:
    using dependencies = keel::uses<Uplink>;
    explicit Recorder(dependencies d);
};
```

That's the *null object* pattern. When doing nothing would be wrong (a `Storage` that
pretends to save), dependents should declare `optional<>` and decide what to do.

Keep in mind: **an option that isn't picked is still compiled in.** Its code is in the
binary. To leave a feature out of the binary, use a different composition
([Several compositions in one program](composition.md#several-compositions-in-one-program)).
