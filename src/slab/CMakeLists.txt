cmake_minimum_required(VERSION 3.20)
project(slab LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)   # compile_commands.json for clangd

# Debug by default: keeps assert() enabled in slab.c.
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

option(SLAB_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" ON)
if(SLAB_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)
# Silences nullability warnings from this machine's /usr/local/include headers.
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
    add_compile_options(-Wno-nullability-completeness -Wno-nullability-extension)
endif()

# slab.c is compiled straight into the test. As a static library it breaks while
# slab.c defines no functions: llvm-ranlib then writes an archive that Apple's
# ld rejects with "archive member '/' not a mach-o file".
add_executable(slab_test slab_test.c slab.c)

enable_testing()
add_test(NAME slab_test COMMAND slab_test)
