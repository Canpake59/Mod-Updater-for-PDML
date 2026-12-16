file(GLOB MU_CORE_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
add_library(mu_core STATIC ${MU_CORE_SRC} ${PROJECT_SOURCE_DIR}/third_party/miniz/miniz.c)
target_include_directories(mu_core PUBLIC include ${PROJECT_SOURCE_DIR}/third_party ${PROJECT_SOURCE_DIR}/third_party/miniz)

file(GLOB MU_CORE_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)
add_executable(mu_core_tests ${MU_CORE_TESTS})
target_link_libraries(mu_core_tests PRIVATE mu_core)
target_compile_definitions(mu_core_tests PRIVATE MU_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
add_test(NAME mu_core_tests COMMAND mu_core_tests)
