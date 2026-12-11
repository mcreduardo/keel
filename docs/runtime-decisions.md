# Decisions at runtime

[keel](../README.md) › docs › Decisions at runtime

The composition is fixed at compile time, but configuration is only known at runtime.
Three tools, from the simplest:

- [a component that creates the configured implementation](#first-choice-a-component-that-creates-the-configured-one)
  in `init()`, when the implementations need the same dependencies;
- [a different composition](composition.md#several-compositions-in-one-program), when
  the answer is known before `main()` composes (a build, a product, a flag `main()` reads);
- [`keel::Boot<...>` and `keel::Choice<...>`](#keelboot-and-keelchoice-decide-before-building),
  when the implementations need different dependencies, some of which can't come up
  everywhere.

keel keeps the compile-time guarantee in all three: a component that requires something
gets it, in every configuration.

## First choice: a component that creates the configured one

When the implementations need the same dependencies, make them plain classes, and let one
component create the configured one in `init()` and forward the interface to it:

```cpp
struct Cache {
    virtual ~Cache() = default;
    virtual bool get(std::string_view key, std::string& value) = 0;
};

class RedisCache : public Cache { /* ... */ };   // plain classes, not components
class MemoryCache : public Cache { /* ... */ };

class CacheComponent : public keel::Component<Config, Logger>, public keel::Provides<Cache>, public Cache {
public:
    bool get(std::string_view key, std::string& value) override { return impl_->get(key, value); }

private:
    void init() override {
        const Config& config = getComponent<Config>();
        if (config.cache() == "redis") {
            impl_ = std::make_unique<RedisCache>(config.redisUrl(), getComponent<Logger>());
        } else {
            impl_ = std::make_unique<MemoryCache>(config.cacheSize());
        }
    }
    std::unique_ptr<Cache> impl_;
};

class Repository : public keel::Component<Cache> { /* ... */ };  // gets the CacheComponent
```

It is ordinary C++, with nothing new to learn, and there is always exactly one `Cache`.
The trade-offs:

- The component declares the **union of the dependencies** of every implementation
  (`Logger` above, even when the memory cache doesn't use it), so they are all built and
  initialized, in every configuration.
- The implementations **aren't components**: no lifecycle hooks of their own, no
  `keel::AsyncInit`, no timings, no box in `toDot()`. The component forwards what they
  need.
- Forwarding the interface is boilerplate, one line per member function.

Use it whenever the union is cheap and can't fail. When one implementation needs
something that can't come up everywhere (a connection, a device, a certificate), use a
choice.

## `keel::Boot` and `keel::Choice`: decide before building

A choice lists its options and decides between them, once the components it reads are
up. Only the option picked is built:

```cpp
using Redis = keel::Bundle<RedisCache, RedisConnection>;  // an option may bring its own dependencies

struct CacheChoice : keel::Choice<Redis, MemoryCache> {
    static Pick choose(const Config& config) {
        if (config.cache() == "redis") return pick<Redis>();
        if (config.cache() == "memory") return pick<MemoryCache>();
        throw std::runtime_error("unknown cache '" + config.cache() + "'");
    }
};

class Repository : public keel::Component<Cache> { /* ... */ };  // doesn't know there was a choice

using Service = keel::App<keel::Boot<CliArgs, Config>, Repository, CacheChoice, Logger>;
```

`RedisCache` and `MemoryCache` are ordinary components with `keel::Provides<Cache>`, the
same ones a build-time composition would list. The complete program is
[examples/runtime_choices.cpp](../examples/runtime_choices.cpp).

### `keel::Boot<...>`

- Lists the components the choices read. keel builds and initializes them first, before
  anything else is even constructed.
- A boot component may only depend on boot components (`BootDependsOnMain`).
- Everything in `keel::Boot<...>` must be read by some `choose()`, directly or through its
  dependencies (`BootNotNeeded`). It is for the decisions, not for whatever should come up
  early; without a choice, it is an error.
- List it once (`BootListedTwice`). Bundles inside it are expanded.

### `keel::Choice<Options...>`

- A class that derives from `keel::Choice<Options...>`, listed in `App<...>` like a
  component. It is not a component: keel never constructs it.
- Each option is a component, a `keel::Bundle<...>` of components, or `keel::None` (nothing).
  Each option is listed once, and a choice or `keel::Boot<...>` can't be one
  (`InvalidOption`).
- It defines one `static Pick choose(const T&...)`: static, not a template, not
  overloaded, returning `Pick` (`BadChoose`). Its parameters are what the decision reads;
  each must be a boot component, or an interface exactly one boot component provides
  (`ChooseReadsOutsideBoot`). A `choose()` with no parameters reads nothing.
- `pick<Option>()` makes the `Pick`, for an option exactly as listed; another type
  doesn't compile. A value that matches no option is the place to throw, with your own
  message.
- Several choices in one App are independent; each `choose()` is called once.

### What exists

**In the main list or `keel::Boot<...>`, a component is always there. Inside an option, it
is there exactly when that option is picked.** A component in several options (of the
same choice or of different ones) is built once if any of them is picked. A component may
not be both in an option and listed elsewhere (`ListedAndOption`).

The compiler checks every dependency against that rule, for every run in which the
component that declares it exists:

| A component declares | on something that is | Result |
|---|---|---|
| `T` (required) | always there, or in the same option as the component | fine |
| `T` (required) | provided by every option of one choice (`Cache` above) | fine: the one picked |
| `T` (required) | only in some options | compile error: `NotInEveryRun<C, T, Choice>` |
| `Optional<T>` | only in some options | `findComponent<T>()` returns `nullptr` when not picked |
| `All<I>` | providers only in some options | `NotInEveryRun`; `Optional<All<I>>` may be empty |
| `Optional<All<I>>`, `After<T>`, `After<All<I>>` | anywhere | only what was built |
| `T`, `Optional<T>` or `After<T>` | provided by two things that can exist together | `AmbiguousDependency` |

A component inside an option may require what the same option brings: `RedisCache`
requires `RedisConnection`, and both are in `Redis`.

### What happens at runtime

An App with choices constructs only its boot components. Then `init()`:

1. initializes `keel::Boot<...>`, in dependency order;
2. calls each choice's `choose()` with the boot components;
3. constructs what is always there and the members of the options picked, in dependency
   order;
4. initializes them.

`start()`, `stop()` and `deinit()` cover both parts as one application. A failure anywhere
rolls back what was initialized, boot included; a `choose()` that throws leaves nothing
else constructed. The [lifecycle](lifecycle.md#failures-during-startup) is otherwise the
usual one.

The App keeps its constructor arguments for the components built in `init()`: an lvalue
by reference (it must outlive `init()`), an rvalue by value.

At the root, `app.getComponent<T>()` before `init()` works for boot components (to
configure them); for anything else it throws `keel::Error` ("call it after init()").
After `init()`, it throws for a component in an option that wasn't picked.
`run(&T::f)` on a `T` that exists only in some options doesn't compile
(`RunTargetNotInEveryRun`): call it from a lambda that looks it up first.

Introspection: `initOrder()` lists every component that may exist, boot first. `timings()`
has only those built. `toDot()` marks boot components (`boot`), option members
(`option of CacheChoice`), and, after `init()`, the members not picked, in gray
(`(not picked)`).

## Turning a feature off

A feature that is off in some configurations is a choice with an empty option:

```cpp
struct TelemetryChoice : keel::Choice<Telemetry, keel::None> {
    static Pick choose(const Flags& flags) { return flags.telemetry ? pick<Telemetry>() : pick<keel::None>(); }
};

class Service : public keel::Component<keel::Optional<Telemetry>> { /* findComponent may be nullptr */ };
```

That works when nothing requires `Telemetry`. When something requires an interface the
feature provides, and "do nothing" is a correct implementation of it (drop uploads, skip
metrics), make the do-nothing one an option too:

```cpp
class NullUplink : public keel::Component<>, public keel::Provides<Uplink>, public Uplink {
    void send(const Sample&) override {}  // drop
};

struct UplinkChoice : keel::Choice<keel::Bundle<NetworkUplink, Network>, NullUplink> {
    static Pick choose(const Config& config) {
        return config.online() ? pick<keel::Bundle<NetworkUplink, Network>>() : pick<NullUplink>();
    }
};

class Recorder : public keel::Component<Uplink> { /* ... */ };  // unchanged either way
```

That's the *null object* pattern. When doing nothing would be wrong (a `Storage` that
pretends to save), dependents should declare `Optional<>` and decide what to do.

Keep in mind: **an option that isn't picked is still compiled in.** Its code is in the
binary. To leave a feature out of the binary, use a different composition
([Several compositions in one program](composition.md#several-compositions-in-one-program)).
