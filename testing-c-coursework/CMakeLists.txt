cmake_minimum_required(VERSION 3.20)
project(unishop_bug_lab VERSION 0.2.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ENABLE_SANITIZERS "Enable ASan and UBSan" OFF)
option(ENABLE_COVERAGE "Enable GCC coverage instrumentation" OFF)
option(BUILD_FUZZERS "Build libFuzzer target with Clang" OFF)

find_package(OpenSSL REQUIRED COMPONENTS Crypto)

add_library(unishop
    src/product.c
    src/cart.c
    src/pricing.c
    src/auth.c
    src/order.c
    src/storage.c
    src/files.c
    src/file_io.c
)
target_include_directories(unishop PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(unishop PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
target_link_libraries(unishop PRIVATE OpenSSL::Crypto)

if(ENABLE_SANITIZERS)
    target_compile_options(unishop PUBLIC -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined)
    target_link_options(unishop PUBLIC -fsanitize=address,undefined)
endif()

if(ENABLE_COVERAGE)
    target_compile_options(unishop PUBLIC -O0 -g --coverage)
    target_link_options(unishop PUBLIC --coverage)
endif()

add_executable(unishop_cli src/main.c)
target_link_libraries(unishop_cli PRIVATE unishop)
target_compile_options(unishop_cli PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

include(CTest)
if(BUILD_TESTING)
    function(add_unishop_test name source)
        add_executable(${name} ${source})
        target_link_libraries(${name} PRIVATE unishop)
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
        add_test(NAME ${name} COMMAND ${name})
    endfunction()
    add_unishop_test(unishop_tests tests/test_main.c)
    add_unishop_test(test_product tests/test_product.c)
    add_unishop_test(test_cart tests/test_cart.c)
    add_unishop_test(test_pricing tests/test_pricing.c)
    add_unishop_test(test_order tests/test_order.c)
    add_unishop_test(test_auth tests/test_auth.c)
    add_unishop_test(test_storage tests/test_storage.c)
    add_unishop_test(test_import tests/test_import.c)
    add_unishop_test(test_files tests/test_files.c)
    add_test(NAME unishop_cli_smoke COMMAND unishop_cli)
    set_tests_properties(unishop_cli_smoke PROPERTIES PASS_REGULAR_EXPRESSION
                         "order=1 total=6498 status=0")
endif()

if(BUILD_FUZZERS)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "BUILD_FUZZERS requires Clang")
    endif()
    target_compile_options(unishop PRIVATE -g -O1 -fno-omit-frame-pointer
                           -fsanitize=fuzzer-no-link,address,undefined)
    target_link_options(unishop INTERFACE -fsanitize=address,undefined)
    add_executable(fuzz_import fuzz/fuzz_import.c)
    target_link_libraries(fuzz_import PRIVATE unishop)
    target_compile_options(fuzz_import PRIVATE -g -O1 -fno-omit-frame-pointer
                           -fsanitize=fuzzer,address,undefined)
    target_link_options(fuzz_import PRIVATE -fsanitize=fuzzer,address,undefined)
endif()
