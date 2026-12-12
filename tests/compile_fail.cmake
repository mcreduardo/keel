# Runs one compile-fail test: builds TARGET, which must fail, with output matching
# PATTERN. With COUNT_ERRORS (GCC/Clang output), it must also report exactly ERRORS
# errors: keel promises one error per mistake.
#
# Each test that builds an app also asserts keel::is_valid on the same composition, before
# the app: false if the composition itself is the mistake, true if the mistake is elsewhere
# (a constructor's body, a get<T>() or run() call, the app's policy or externals). The
# guard's message is "is_valid disagrees with keel::app", so the output must not mention
# is_valid: neither that message nor (in the compiler's instantiation notes) an error that
# is_valid caused itself.
#
#   cmake -DBUILD_DIR=... -DTARGET=... -DCONFIG=... -DPATTERN=... -DCOUNT_ERRORS=ON -DERRORS=1
#         -P compile_fail.cmake
set(config_args "")
if(CONFIG)
    set(config_args --config ${CONFIG})  # multi-config generators
endif()
execute_process(
    COMMAND ${CMAKE_COMMAND} --build ${BUILD_DIR} --target ${TARGET} ${config_args}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output)
# Colored diagnostics (CMAKE_COLOR_DIAGNOSTICS) put escape sequences inside the messages.
string(ASCII 27 escape)
string(REGEX REPLACE "${escape}\\[[0-9;]*[mK]" "" output "${output}")

if(result EQUAL 0)
    message(FATAL_ERROR "${TARGET} compiled, but it must not")
endif()
if(NOT output MATCHES "${PATTERN}")
    # MSVC (the compiler without COUNT_ERRORS) still prints some template arguments as
    # internal names (bundles, run targets). There, a pattern that
    # names a diagnostic passes if keel's static_assert fired and the diagnostic's name appears.
    string(REGEX MATCH "[A-Za-z_][A-Za-z0-9_]*<" diagnostic "${PATTERN}")
    if(COUNT_ERRORS OR NOT diagnostic OR NOT output MATCHES "keel:" OR NOT output MATCHES "${diagnostic}")
        message(FATAL_ERROR "${TARGET} failed without the expected diagnostic '${PATTERN}':\n${output}")
    endif()
endif()
if(output MATCHES "is_valid")
    message(FATAL_ERROR "${TARGET}: keel::is_valid is part of the diagnostic:\n${output}")
endif()
if(COUNT_ERRORS)
    string(REGEX MATCHALL "error: " errors "${output}")
    list(LENGTH errors count)
    if(NOT count EQUAL ERRORS)
        message(FATAL_ERROR "${TARGET}: expected ${ERRORS} error(s), got ${count}:\n${output}")
    endif()
endif()
