cmake_minimum_required(VERSION 3.20)
project(btree LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # compile_commands.json for clangd

# Debug by default: keeps assert() enabled (Release defines NDEBUG and strips them).
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# AddressSanitizer + UBSan: catch use-after-free, leaks, overflows in node handling.
option(BTREE_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" ON)
if(BTREE_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)
# This machine has partially annotated libc headers in /usr/local/include that
# flood clang with nullability warnings. They are not from this project.
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
    add_compile_options(-Wno-nullability-completeness -Wno-nullability-extension)
endif()

add_library(btree STATIC btree.c)
target_include_directories(btree PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(btree_test btree_test.c)
target_link_libraries(btree_test PRIVATE btree)

enable_testing()
add_test(NAME btree_test COMMAND btree_test)
