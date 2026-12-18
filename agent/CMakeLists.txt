add_library(mu_agent_core STATIC src/agent_core.cpp src/crash_check.cpp src/thumbs.cpp src/browser.cpp)
target_include_directories(mu_agent_core PUBLIC src)
target_link_libraries(mu_agent_core PUBLIC mu_core ole32 windowscodecs)

add_library(ModUpdaterAgent SHARED src/dllmain.cpp src/winhttp_client.cpp)
target_link_libraries(ModUpdaterAgent PRIVATE mu_agent_core winhttp)

add_executable(mu_agent_tests tests/test_agent_flow.cpp tests/test_crash_check.cpp tests/test_thumbs.cpp tests/test_browser.cpp)
target_link_libraries(mu_agent_tests PRIVATE mu_agent_core)
target_compile_definitions(mu_agent_tests PRIVATE MU_TEST_DATA="${PROJECT_SOURCE_DIR}/core/tests/data")
add_test(NAME mu_agent_tests COMMAND mu_agent_tests)

# Dev tool: dry-run check against the live API (tools/mu_check).
add_executable(mu_check ${PROJECT_SOURCE_DIR}/tools/mu_check/mu_check.cpp src/winhttp_client.cpp)
target_link_libraries(mu_check PRIVATE mu_agent_core winhttp)

# Crash dialog, started by the loader when a new crash report exists (crash_check.h).
add_executable(ModUpdaterCrashCheck WIN32 src/crash_helper.cpp src/winhttp_client.cpp)
target_link_libraries(ModUpdaterCrashCheck PRIVATE mu_agent_core comctl32 shell32 winhttp)
