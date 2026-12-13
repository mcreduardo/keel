add_executable(keel_tests
    main.cpp
    error_test.cpp
    compose_test.cpp
    declarations_test.cpp
    external_test.cpp
    named_test.cpp
    lifecycle_test.cpp
    optional_test.cpp
    after_test.cpp
    run_test.cpp
    interfaces_test.cpp
    all_test.cpp
    choice_test.cpp
    bundle_test.cpp
    is_valid_test.cpp
    introspection_test.cpp
    async_test.cpp
)
target_link_libraries(keel_tests PRIVATE keel::keel)
if(MSVC)
    target_compile_options(keel_tests PRIVATE /W4 /permissive-)
else()
    target_compile_options(keel_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()
# The 300-component test fits the default constexpr limits of GCC and Clang 17+; MSVC and older
# Clang need more steps.
if(MSVC)
    target_compile_options(keel_tests PRIVATE /constexpr:steps10000000 /bigobj)  # Debug: many sections
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 17)
    target_compile_options(keel_tests PRIVATE -fconstexpr-steps=10000000)
endif()
add_test(NAME keel_tests COMMAND keel_tests)
# The threaded tests wait for each other with timeouts of 5 s; a hang must not stall ctest.
set_tests_properties(keel_tests PROPERTIES TIMEOUT 120)

# Its own executable: it replaces the global operator new to count allocations. Not built
# with ThreadSanitizer, whose runtime defines operator new too (the link fails).
if(NOT CMAKE_CXX_FLAGS MATCHES "-fsanitize=thread")
    add_executable(keel_alloc_tests main.cpp alloc_test.cpp)
    target_link_libraries(keel_alloc_tests PRIVATE keel::keel)
    if(MSVC)
        target_compile_options(keel_alloc_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(keel_alloc_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME keel_alloc_tests COMMAND keel_alloc_tests)
endif()

# keel.hpp is generated from the development headers in include/keel/ (tools/amalgamate.py).
# This test builds against those headers, so that they keep compiling on their own;
# amalgamate_check fails if keel.hpp is not what the generator makes of them.
add_executable(keel_split_headers_test split_headers_test.cpp)
target_include_directories(keel_split_headers_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
target_compile_features(keel_split_headers_test PRIVATE cxx_std_20)
target_link_libraries(keel_split_headers_test PRIVATE Threads::Threads)
if(MSVC)
    target_compile_options(keel_split_headers_test PRIVATE /W4 /permissive-)
else()
    target_compile_options(keel_split_headers_test PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME keel_split_headers_test COMMAND keel_split_headers_test)

find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME amalgamate_check
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/amalgamate.py --check)
else()
    message(STATUS "keel: Python 3 not found; skipping the amalgamate_check test (tools/amalgamate.py --check)")
endif()

# Compile-fail tests: compile_fail/<name>.cpp must not compile, the output must match
# <pattern>, and (GCC/Clang) there must be exactly one error, or [errors] if given. The
# targets are excluded from the normal build; each test builds its own. They share the
# build tree, so they don't run in parallel.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set(KEEL_COUNT_ERRORS ON)
else()
    set(KEEL_COUNT_ERRORS OFF)
endif()

function(keel_compile_fail name pattern)
    set(errors 1)
    if(ARGC GREATER 2)
        set(errors ${ARGV2})
    endif()
    add_library(${name} OBJECT EXCLUDE_FROM_ALL compile_fail/${name}.cpp)
    target_link_libraries(${name} PRIVATE keel::keel)
    if(MSVC)
        target_compile_options(${name} PRIVATE /constexpr:steps1000000)  # large_cycle
    endif()
    add_test(NAME compile_fail.${name}
             COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR} -DTARGET=${name} -DCONFIG=$<CONFIG>
                     "-DPATTERN=${pattern}" -DCOUNT_ERRORS=${KEEL_COUNT_ERRORS} -DERRORS=${errors}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/compile_fail.cmake)
    set_tests_properties(compile_fail.${name} PROPERTIES RESOURCE_LOCK keel_build_tree)
endfunction()

# MSVC prints template arguments without a space after the comma: ", ?" matches both. It
# also adds a calling convention to member function pointers: "int (__cdecl Cli::*)()".
# The composition's list.
keel_compile_fail(abstract_component "AbstractComponent<Sink>")
keel_compile_fail(not_a_component "NotAComponent<int>")
keel_compile_fail(undefined_component "NotAComponent<Settings>")
keel_compile_fail(marker_in_composition "NotAComponent<keel::stages<keel::start_stop> ?>")
keel_compile_fail(private_component "ConstructorMismatch<Hidden, ?keel::dependencies<Hidden> ?>")
keel_compile_fail(duplicate_component "DuplicateComponent<Logger>")
keel_compile_fail(empty_composition "EmptyComposition<>")
keel_compile_fail(only_externals "EmptyComposition<>")
keel_compile_fail(throwing_destructor "ThrowingDestructor<Logger>")
keel_compile_fail(bundle_duplicate "DuplicateComponent<Logger>")
keel_compile_fail(bundle_not_a_component "NotAComponent<int>")
keel_compile_fail(bundle_missing_dependency "MissingDependency<Router, ?Logger>")
keel_compile_fail(duplicate_bundle "DuplicateBundle<keel::bundle<Config, ?Logger ?> ?>")
keel_compile_fail(external_in_boot "NotAComponent<keel::external<Args> ?>")

# A component's declarations and constructor.
keel_compile_fail(wrong_declaration_dependencies "WrongDeclaration<Server, ?keel::uses<> ?>")
keel_compile_fail(wrong_declaration_ordering "WrongDeclaration<Server, ?keel::after<> ?>")
keel_compile_fail(wrong_declaration_provides "WrongDeclaration<DiskStorage, ?keel::implements<> ?>")
keel_compile_fail(wrong_declaration_lifecycle "WrongDeclaration<Server, ?keel::stages<> ?>")
keel_compile_fail(wrong_declaration_specialization "WrongDeclaration<Server, ?keel::uses<> ?>")
keel_compile_fail(constructor_mismatch_dependencies "ConstructorMismatch<Server, ?keel::uses<Logger> ?>")
keel_compile_fail(constructor_mismatch_values "ConstructorMismatch<Server, ?keel::dependencies<Server> ?>")
keel_compile_fail(constructor_mismatch_default "ConstructorMismatch<Server, ?keel::dependencies<Server> ?>")
keel_compile_fail(private_dependencies "PrivateDeclaration<Server>")
keel_compile_fail(duplicate_dependency "DuplicateDependency<Server>")
keel_compile_fail(required_and_optional "DuplicateDependency<Server>")
keel_compile_fail(required_and_after "DuplicateDependency<Server>")
keel_compile_fail(required_and_all "DuplicateDependency<HealthEndpoint>")
keel_compile_fail(all_and_optional_all "DuplicateDependency<PluginMenu>")
keel_compile_fail(after_and_all "DuplicateDependency<PluginMenu>")
keel_compile_fail(after_all_and_required "DuplicateDependency<PluginMenu>")
keel_compile_fail(require_valid "MissingDependency<Server, ?Logger>")
keel_compile_fail(require_valid_duplicate_entry "DuplicateDependency<Server>")
keel_compile_fail(nested_optional "InvalidDependency<Server, ?keel::optional<keel::optional<Metrics> ?> ?>")
keel_compile_fail(const_optional "InvalidDependency<Server, ?keel::optional<const Metrics> ?>")
keel_compile_fail(reference_dependency "InvalidDependency<Server, ?Config ?&>")
keel_compile_fail(invalid_after "InvalidDependency<Server, ?keel::after<keel::optional<Metrics> ?> ?>")
keel_compile_fail(invalid_after_all "InvalidDependency<PluginMenu, ?keel::after<keel::all<const Plugin> ?> ?>")
keel_compile_fail(invalid_all "InvalidDependency<PluginMenu, ?keel::all<const Plugin> ?>")
keel_compile_fail(invalid_optional_all "InvalidDependency<PluginMenu, ?keel::optional<keel::all<keel::optional<Plugin> ?> ?> ?>")
keel_compile_fail(misnested_all "InvalidDependency<PluginMenu, ?keel::all<keel::optional<Plugin> ?> ?>")
keel_compile_fail(misnested_all_find "InvalidDependency<PluginMenu, ?keel::all<keel::optional<Plugin> ?> ?>")
keel_compile_fail(bundle_as_dependency "InvalidDependency<Server, ?keel::after<keel::bundle<Config, ?Logger ?> ?> ?>")
keel_compile_fail(bundle_twice_in_list "InvalidDependency<Server, ?keel::bundle<Config, ?Logger ?> ?>")
keel_compile_fail(implements_in_uses "InvalidDependency<DiskStorage, ?keel::implements<Storage> ?>")
keel_compile_fail(implements_in_uses_twice "InvalidDependency<DiskStorage, ?keel::implements<Storage> ?>")
keel_compile_fail(after_in_uses "OrderingInUses<Server, ?keel::after<Config> ?>")

# keel::uses<...>::get, find and all.
keel_compile_fail(undeclared_dependency "get<T>\\(\\) requires T in this class's keel::uses")
keel_compile_fail(undeclared_optional "find<T>\\(\\) requires keel::optional<T>")
keel_compile_fail(undeclared_all "all<I>\\(\\) requires keel::all<I> or keel::optional<keel::all<I>>")
keel_compile_fail(get_on_optional "T is declared keel::optional<T>; use find<T>\\(\\)")
keel_compile_fail(find_on_required "T is a required dependency; use get<T>\\(\\)")
keel_compile_fail(get_on_all "T is declared keel::all<T> \\(or keel::optional<keel::all<T>>\\); use all<T>\\(\\)")
keel_compile_fail(find_on_all "T is declared keel::all<T> \\(or keel::optional<keel::all<T>>\\); use all<T>\\(\\)")
keel_compile_fail(all_on_required "I is a required dependency \\(one provider\\); use get<I>\\(\\)")
keel_compile_fail(all_on_optional "I is declared keel::optional<I> \\(at most one provider\\); use find<I>\\(\\)")
keel_compile_fail(get_on_ordering "get<T>\\(\\) requires T in this class's keel::uses")
keel_compile_fail(find_on_ordering "find<T>\\(\\) requires keel::optional<T>")
keel_compile_fail(all_on_ordering "all<I>\\(\\) requires keel::all<I>")
keel_compile_fail(accessor_mistakes "get<T>\\(\\) requires T.*T is a required dependency.*I is a required dependency" 3)

# The dependency graph.
keel_compile_fail(missing_dependency "MissingDependency<Server, ?Logger>")
keel_compile_fail(missing_dependencies "MissingDependency<Server, ?Logger>.*MissingDependency<Exporter, ?Config>" 2)
keel_compile_fail(dependency_cycle "DependencyCycle<keel::detail::TypeList<P, ?Q, ?R> ?>")
keel_compile_fail(two_cycles "DependencyCycle<keel::detail::TypeList<A, ?B, ?C, ?D> ?>")
keel_compile_fail(large_cycle "DependencyCycle<keel::detail::TypeList<Link<1>, ?Link<0> ?> ?>")
keel_compile_fail(self_cycle "DependencyCycle<keel::detail::TypeList<C> ?>")
keel_compile_fail(optional_cycle "DependencyCycle<keel::detail::TypeList<Store, ?Cache> ?>")
keel_compile_fail(after_cycle "DependencyCycle<keel::detail::TypeList<Pool, ?Worker> ?>")
keel_compile_fail(introspection_on_cycle "DependencyCycle<keel::detail::TypeList<P, ?Q> ?>")
keel_compile_fail(result_on_invalid "MissingDependency<Server, ?Logger>")
keel_compile_fail(ambiguous_dependency "(AmbiguousDependency<Service, ?Storage.*make them options of one keel::choice|make them options of one keel::choice.*AmbiguousDependency<Service, ?Storage)")
keel_compile_fail(ambiguous_optional "AmbiguousDependency<Service, ?Storage, ?keel::detail::TypeList<DiskStorage, ?MemoryStorage ?> ?>")
keel_compile_fail(after_ambiguous "AmbiguousDependency<Backup, ?Storage, ?keel::detail::TypeList<DiskStorage, ?MemoryStorage ?> ?>")
keel_compile_fail(ambiguous_dependency_no_cycle "AmbiguousDependency<A, ?Storage, ?keel::detail::TypeList<B, ?C ?> ?>")
keel_compile_fail(root_get_ambiguous "AmbiguousInterface<Storage, ?keel::detail::TypeList<DiskStorage, ?MemoryStorage ?> ?>")
keel_compile_fail(root_get_not_provided "NotInApp<Storage>")
keel_compile_fail(root_get_inherited_ambiguous "AmbiguousInterface<Clock, ?keel::detail::TypeList<Clock, ?FakeClock ?> ?>")
keel_compile_fail(root_get_broken_provider "NotDerivedFromInterface<MemoryCache, ?Cache>")
keel_compile_fail(provides_without_deriving "NotDerivedFromInterface<DiskStorage, ?Storage>")
keel_compile_fail(provides_private_base "NotDerivedFromInterface<DiskStorage, ?Storage>")
keel_compile_fail(provides_ambiguous_base "NotDerivedFromInterface<DiskStorage, ?Storage>")
keel_compile_fail(private_provides "PrivateDeclaration<DiskStorage>")
keel_compile_fail(invalid_provides "NotDerivedFromInterface<DiskStorage, ?const Storage>")
keel_compile_fail(two_broken_providers "(NotDerivedFromInterface<DiskStorage, ?Storage>.*NotDerivedFromInterface<MemoryStorage, ?Storage>|NotDerivedFromInterface<MemoryStorage, ?Storage>.*NotDerivedFromInterface<DiskStorage, ?Storage>)" 2)
keel_compile_fail(undeclared_provider "UndeclaredProvider<Server, ?Metrics, ?PrometheusMetrics>")
keel_compile_fail(undeclared_optional_provider "UndeclaredProvider<Server, ?Metrics, ?PrometheusMetrics>")
keel_compile_fail(undeclared_after_provider "UndeclaredProvider<Server, ?Metrics, ?PrometheusMetrics>")
keel_compile_fail(undeclared_subclass "UndeclaredProvider<Service, ?Clock, ?FakeClock>")
keel_compile_fail(all_without_provider "MissingProvider<HealthEndpoint, ?HealthCheck>")
keel_compile_fail(all_left_out "UndeclaredProvider<HealthEndpoint, ?HealthCheck, ?Cache>")
keel_compile_fail(all_left_out_subclass "UndeclaredProvider<Report, ?Clock, ?FakeClock>")
keel_compile_fail(optional_all_left_out "UndeclaredProvider<PluginMenu, ?Plugin, ?Spellcheck>")
keel_compile_fail(after_all_left_out "UndeclaredProvider<PluginMenu, ?Plugin, ?Spellcheck>")
keel_compile_fail(all_cycle "DependencyCycle<keel::detail::TypeList<HealthEndpoint, ?Database> ?>")
keel_compile_fail(provider_lists_all "DependencyCycle<keel::detail::TypeList<AllChecks> ?>")
keel_compile_fail(provider_lists_all_alone "DependencyCycle<keel::detail::TypeList<AllChecks> ?>")
keel_compile_fail(provider_lists_optional_all "DependencyCycle<keel::detail::TypeList<AnyChecks> ?>")
keel_compile_fail(provider_lists_after "DependencyCycle<keel::detail::TypeList<LateCheck> ?>")
keel_compile_fail(provider_lists_after_beside_another "DependencyCycle<keel::detail::TypeList<LateCheck> ?>")
keel_compile_fail(provider_lists_after_all "DependencyCycle<keel::detail::TypeList<LateCheck> ?>")
keel_compile_fail(provider_requires_itself_beside_another "DependencyCycle<keel::detail::TypeList<Wrapper> ?>")
keel_compile_fail(provider_optional_itself_beside_another "DependencyCycle<keel::detail::TypeList<Wrapper> ?>")
keel_compile_fail(provider_subclass_lists_all "DependencyCycle<keel::detail::TypeList<RemoteChecks> ?>")
keel_compile_fail(two_providers_list_all "DependencyCycle<keel::detail::TypeList<Local, ?Remote> ?>")

# keel::boot<...> and keel::choice.
keel_compile_fail(bad_choose_missing "BadChoose<Mode>")
keel_compile_fail(bad_choose_return "BadChoose<Mode>")
keel_compile_fail(select_not_an_option "select<Option>\\(\\) needs one of this keel::choice's options")
keel_compile_fail(boot_depends_on_main "BootDependsOnMain<Settings, ?Vault>")
keel_compile_fail(boot_listed_twice "BootListedTwice<>")
keel_compile_fail(boot_not_needed "BootNotNeeded<Logger>")
keel_compile_fail(boot_without_choice "BootNotNeeded<Config>")
keel_compile_fail(choose_reads_outside_boot "ChooseReadsOutsideBoot<Mode, ?Logger>")
keel_compile_fail(invalid_option_choice "InvalidOption<Outer, ?Inner>")
keel_compile_fail(invalid_option_repeated "InvalidOption<Mode, ?Fast>")
keel_compile_fail(listed_and_option "ListedAndOption<Mode, ?Fast>")
keel_compile_fail(choice_cycle "DependencyCycle<keel::detail::TypeList<Repository, ?MemoryCache ?> ?>")
keel_compile_fail(provider_lists_all_in_option "DependencyCycle<keel::detail::TypeList<AllChecks> ?>")
keel_compile_fail(not_in_every_run "NotInEveryRun<Dashboard, ?Uplink, ?UplinkChoice>")
keel_compile_fail(not_in_every_run_provider "NotInEveryRun<Writer, ?Sink, ?Sinks>")
keel_compile_fail(not_in_every_run_other_choice "NotInEveryRun<Recorder, ?Uplink, ?Uplinks>")
keel_compile_fail(not_in_every_run_all "NotInEveryRun<HealthEndpoint, ?HealthCheck, ?Checks>")
keel_compile_fail(ambiguous_option_and_main "AmbiguousDependency<Repository, ?Cache, ?keel::detail::TypeList<MemoryCache, ?RedisCache ?> ?>")
keel_compile_fail(after_ambiguous_option_and_main "AmbiguousDependency<Flusher, ?Cache, ?keel::detail::TypeList<MemoryCache, ?RedisCache ?> ?>")

# Stages, the app and its policy.
keel_compile_fail(stage_not_in_app "StageNotInApp<homing, ?keel::detail::TypeList<Arm> ?>")
keel_compile_fail(cannot_do_stage "CannotDoStage<Server, ?keel::start_stop>")
keel_compile_fail(down_not_noexcept "CannotDoStage<Arm, ?homing>")
keel_compile_fail(duplicate_stage "DuplicateStage<keel::start_stop>")
keel_compile_fail(not_a_stage "NotAStage<Config>")
keel_compile_fail(nested_choice "MisplacedChoice<Inner>")
keel_compile_fail(choice_in_boot "MisplacedChoice<Storage>")
keel_compile_fail(duplicate_choice "DuplicateComponent<Storage>")
keel_compile_fail(empty_choice "EmptyChoice<Nothing>")
keel_compile_fail(choose_non_const "BadChoose<Storage>")
keel_compile_fail(dependency_on_choice "InvalidDependency<Service, ?Storage>")
keel_compile_fail(named_without_constructor "ConstructorMismatch<keel::named<Uart")
keel_compile_fail(derived_uses_alias "WrongDeclaration<Worker, ?keel::uses<> ?>")
keel_compile_fail(list_mistake_with_external "DuplicateComponent<Logger>")
keel_compile_fail(throwing_stop "CannotDoStage<Server, ?keel::start_stop>")
keel_compile_fail(undeclared_lifecycle "UndeclaredLifecycle<Server, ?keel::start_stop>")
keel_compile_fail(testing_up_not_a_stage "the stage isn't one of this app's stages")
keel_compile_fail(own_thread_not_composed "OwnThreadNotComposed<Driver>")
keel_compile_fail(not_a_policy "the third template argument of keel::app is an execution policy")
keel_compile_fail(app_without_composition "Composition is a keel::composition<...>")
keel_compile_fail(wrong_externals "ExternalsMismatch<keel::detail::TypeList<Args, ?Env ?>, ?keel::detail::TypeList<Env, ?Args ?> ?>")

# run().
keel_compile_fail(run_member_of_non_component "RunTargetNotComposed<Cli, ?int")
keel_compile_fail(run_member_not_callable "RunTargetNotCallable<int ?\\(.*Cli::\\*\\)\\(int\\)")
keel_compile_fail(run_rvalue_member "RunTargetNotCallable<int ?\\(.*Cli::\\*\\)\\(\\) ?&&")
keel_compile_fail(run_not_callable "RunNotCallable<")
keel_compile_fail(run_not_an_app "NotAnApp<Cli>")
keel_compile_fail(run_generic_lambda_error "nope")
keel_compile_fail(run_ambiguous_interface "RunTargetAmbiguous<Shell, ?keel::detail::TypeList<Terminal, ?Console ?> ?>")
keel_compile_fail(run_broken_provider "NotDerivedFromInterface<MemoryCache, ?Cache>")
keel_compile_fail(run_inherited_member "RunTargetNotComposed<Loop, ?int")
keel_compile_fail(run_target_not_in_every_run "RunTargetNotInEveryRun<Uplink, ?UplinkChoice>")
keel_compile_fail(run_target_not_in_every_run_interface "RunTargetNotInEveryRun<Shell, ?Shells>")
