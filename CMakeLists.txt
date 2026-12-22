cmake_minimum_required(VERSION 3.20)
project(BankLab6 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_ASAN "Enable AddressSanitizer" OFF)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(bank bank.cpp)

add_executable(laba6 main.cpp)
target_link_libraries(laba6 PRIVATE bank)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()

add_executable(test_bank test_bank.cpp)
target_link_libraries(test_bank PRIVATE bank GTest::gtest_main)

if(ENABLE_ASAN)
    foreach(target bank laba6 test_bank)
        target_compile_options(${target} PRIVATE -fsanitize=address -fno-omit-frame-pointer)
    endforeach()
    target_link_options(laba6 PRIVATE -fsanitize=address)
    target_link_options(test_bank PRIVATE -fsanitize=address)
endif()

include(GoogleTest)
gtest_discover_tests(test_bank DISCOVERY_MODE PRE_TEST)
