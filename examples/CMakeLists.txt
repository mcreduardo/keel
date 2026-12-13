# Each example is a program that builds and runs on its own; ctest runs each one (some
# with arguments) and checks its exit code and output. compile_errors.cpp builds as a
# program without KEEL_ERROR, and once per KEEL_ERROR value as a compile-fail test, with the
# runner of keel's own compile-fail tests (tests/compile_fail.cmake).

function(keel_example name)
    add_executable(keel_example_${name} ${name}.cpp)
    set_target_properties(keel_example_${name} PROPERTIES OUTPUT_NAME ${name})
    target_link_libraries(keel_example_${name} PRIVATE keel::keel)
    if(MSVC)
        target_compile_options(keel_example_${name} PRIVATE /W4 /permissive- /constexpr:steps1000000)
    else()
        target_compile_options(keel_example_${name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# keel_example_run(<example> <test name> <expected exit code> <output regex> [args...])
# Checks the exit code and that the output matches the regex (run_example.cmake).
function(keel_example_run name test exit pattern)
    string(REPLACE ";" "|" args "${ARGN}")
    add_test(NAME example.${test}
             COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:keel_example_${name}> "-DARGS=${args}" -DEXIT=${exit}
                     "-DPATTERN=${pattern}" -P ${CMAKE_CURRENT_SOURCE_DIR}/run_example.cmake)
    set_tests_properties(example.${test} PROPERTIES TIMEOUT 60)
endfunction()

keel_example(compose)
keel_example_run(compose compose 0 "hello, Ada \\(tick 2\\).*without a Clock.*hello, Ada\n" Ada)

keel_example(interfaces)
keel_example_run(interfaces interfaces 0 "using disk storage.*health network  ok.*fake recorded: answer@42.*no app.*fake recorded: answer@42")

keel_example(lifecycle)
keel_example_run(lifecycle lifecycle 0 "run returned 3.*step by step.*start  HttpServer.*deinit Logger")
keel_example_run(lifecycle lifecycle.fail 1 "start  Database\n  stop   Database\n  deinit HttpServer.*startup failed: cannot listen on port 8080" --fail)

keel_example(stages)
keel_example_run(stages stages 0 "home   Gantry.*home   Gripper.*start  PickLoop.*move   Gantry.*stop   PickLoop\n  park   Gripper\n  park   Gantry\n.*alone.*home   Gripper[^\n]*\n  park   Gripper")

keel_example(named)
keel_example_run(named named 0 "open /dev/ttyS1 at 9600 baud \\(gps\\).*open /dev/ttyS2 at 57600 baud \\(radio\\).*gps on /dev/ttyS1\n  radio on /dev/ttyS2")

keel_example(runtime_choices)
keel_example_run(runtime_choices runtime_choices 0 "^serving with the memory cache and no compression\n$")
keel_example_run(runtime_choices runtime_choices.redis 0 "serving with the redis cache and zip compression\n  telemetry: request" --redis --zip --telemetry)
keel_example_run(runtime_choices runtime_choices.both 1 "^error: choose one cache: --redis or --memory\n$" --redis --memory)

keel_example(async)
keel_example_run(async async 0 "init   Cache      \\(other thread\\).*init   HttpServer \\(main thread\\).*start  Feed       \\(other thread\\).*stop   Feed       \\(other thread\\)")
keel_example_run(async async.parallel 0 "init   Database.*init   HttpServer.*start  Feed.*stop   HttpServer" --parallel)
keel_example_run(async async.sync 0 "init   Cache      \\(main thread\\).*start  Feed       \\(main thread\\)" --sync)

keel_example(introspection)
keel_example_run(introspection introspection 0 "init order: Config Logger Database Metrics Cache HealthEndpoint\n.*construct +Config.*up +start_stop HealthEndpoint.*down +start_stop HealthEndpoint")
keel_example_run(introspection introspection.dot 0 "^digraph keel \\{.*n0 -> n2 \\[style=bold, label=\"HealthCheck\"\\];" dot)

keel_example(bundles)
keel_example_run(bundles bundles 0 "connected to postgres.*serving")
keel_example_run(bundles bundles.bench 0 "connected to in-memory.*serving" --bench)

keel_example(telemetryd)
keel_example_run(telemetryd telemetryd 0 "\\[info\\] export to collector.local:9000: mean=[0-9.]+\n\\[info\\] export to collector.local:9000: mean=[0-9.]+\n\\[info\\] export to collector.local:9000: mean=[0-9.]+\n.*logger down" --rounds 3)
keel_example_run(telemetryd telemetryd.bad_rounds 2 "--rounds needs a positive number" --rounds x)
keel_example_run(telemetryd telemetryd.unknown_flag 2 "unknown argument: --verbose" --verbose --rounds 1)

keel_example(compile_errors)
keel_example_run(compile_errors compile_errors 0 "^$")

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set(count_errors ON)
else()
    set(count_errors OFF)
endif()

# keel_example_error(<KEEL_ERROR value> <regex the compiler output must match>)
# Exactly one error per case (GCC/Clang), as keel promises.
function(keel_example_error number pattern)
    set(target keel_example_error_${number})
    add_library(${target} OBJECT EXCLUDE_FROM_ALL compile_errors.cpp)
    target_compile_definitions(${target} PRIVATE KEEL_ERROR=${number})
    target_link_libraries(${target} PRIVATE keel::keel)
    if(MSVC)
        target_compile_options(${target} PRIVATE /constexpr:steps1000000)
    endif()
    add_test(NAME example.compile_errors.${number}
             COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR} -DTARGET=${target} -DCONFIG=$<CONFIG>
                     "-DPATTERN=${pattern}" -DCOUNT_ERRORS=${count_errors} -DERRORS=1
                     -P ${PROJECT_SOURCE_DIR}/tests/compile_fail.cmake)
    set_tests_properties(example.compile_errors.${number} PROPERTIES RESOURCE_LOCK keel_build_tree)
endfunction()

# MSVC prints template arguments without a space after the comma: ", ?" matches both.
keel_example_error(1 "NotAComponent<Settings>")
keel_example_error(2 "DuplicateComponent<Logger>")
keel_example_error(3 "AbstractComponent<Sink>")
keel_example_error(4 "EmptyComposition<>")
keel_example_error(5 "DuplicateBundle<keel::bundle<Config, ?Logger ?> ?>")
keel_example_error(6 "MissingDependency<Server, ?Logger>")
keel_example_error(7 "DependencyCycle<keel::detail::TypeList<P, ?Q, ?R> ?>")
keel_example_error(8 "InvalidDependency<Server, ?keel::optional<const Metrics> ?>")
keel_example_error(9 "DuplicateDependency<Server>")
keel_example_error(10 "NotDerivedFromInterface<Archive, ?Storage>")
keel_example_error(11 "WrongDeclaration<S3Storage, ?keel::implements<> ?>")
keel_example_error(12 "AmbiguousDependency<Service, ?Storage, ?keel::detail::TypeList<DiskStorage, ?MemoryStorage ?> ?>")
keel_example_error(13 "UndeclaredProvider<Server, ?Metrics, ?PrometheusMetrics>")
keel_example_error(14 "MissingProvider<HealthEndpoint, ?HealthCheck>")
keel_example_error(15 "get<T>\\(\\) requires T in this class's keel::uses<...>")
keel_example_error(16 "T is declared keel::optional<T>; use find<T>\\(\\)")
keel_example_error(17 "OrderingInUses<Server, ?keel::after<Logger> ?>")
keel_example_error(18 "T is a required dependency; use get<T>\\(\\)")
keel_example_error(19 "I is a required dependency \\(one provider\\); use get<I>\\(\\)")
keel_example_error(20 "CannotDoStage<Server, ?keel::start_stop>")
keel_example_error(21 "NotInApp<Storage>")
keel_example_error(22 "AmbiguousInterface<Storage, ?keel::detail::TypeList<DiskStorage, ?MemoryStorage ?> ?>")
keel_example_error(23 "RunTargetNotComposed<Cli, ?int")
keel_example_error(24 "RunTargetAmbiguous<Shell, ?keel::detail::TypeList<Terminal, ?Console ?> ?>")
keel_example_error(25 "RunTargetNotCallable<int ?\\(.*Cli::\\*\\)\\(int\\)")
keel_example_error(26 "RunNotCallable<")
keel_example_error(27 "NotAnApp<Logger>")
keel_example_error(28 "MissingDependency<Server, ?Logger>")
keel_example_error(29 "NotInEveryRun<Dashboard, ?Uplink, ?UplinkChoice>")
keel_example_error(30 "BootDependsOnMain<Logger, ?Config>")
keel_example_error(31 "BootNotNeeded<Logger>")
keel_example_error(32 "BootListedTwice<>")
keel_example_error(33 "BadChoose<StorageChoice>")
keel_example_error(34 "ChooseReadsOutsideBoot<StorageChoice, ?Logger>")
keel_example_error(35 "InvalidOption<StorageChoice, ?DiskStorage>")
keel_example_error(36 "ListedAndOption<StorageChoice, ?DiskStorage>")
keel_example_error(37 "RunTargetNotInEveryRun<Uplink, ?UplinkChoice>")
keel_example_error(38 "select<Option>\\(\\) needs one of this keel::choice's options")
keel_example_error(39 "ConstructorMismatch<Server, ?keel::uses<Logger> ?>")
keel_example_error(40 "StageNotInApp<homing, ?keel::detail::TypeList<Gantry> ?>")
keel_example_error(41 "UndeclaredLifecycle<Server, ?keel::start_stop>")
keel_example_error(42 "ThrowingDestructor<Server>")
keel_example_error(43 "OwnThreadNotComposed<Database>")
keel_example_error(44 "an app's constructor takes the composition's keel::external<T> objects")
keel_example_error(45 "PrivateDeclaration<Server>")
keel_example_error(46 "MisplacedChoice<StorageChoice>")
keel_example_error(47 "DuplicateStage<keel::start_stop>")
keel_example_error(48 "NotAStage<Logger>")
keel_example_error(49 "EmptyChoice<StorageChoice>")
