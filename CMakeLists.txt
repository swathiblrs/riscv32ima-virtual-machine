cmake_minimum_required(VERSION 3.20)

project(isa_project VERSION 0.1.0 LANGUAGES CXX)

# permits C++ through the 2023 standard.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Enable useful compiler warnings.
if (CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wshadow
    )
endif()

# Main executable.
add_executable(isa
    src/main.cpp
)

add_library(isa_machine
    src/config/config.cpp
    src/elf/elf_loader.cpp
    src/machine/branch_predictor.cpp
    src/machine/cache.cpp
    src/machine/machine.cpp
    src/machine/mmu.cpp
    src/pipeline/fetch.cpp
    src/pipeline/pipeline.cpp
)

target_include_directories(isa_machine PUBLIC include)

# Threading support for the five pipeline-stage threads.
find_package(Threads REQUIRED)

target_link_libraries(isa PRIVATE isa_machine Threads::Threads)

include(CTest)

if (BUILD_TESTING)
    add_executable(machine_tests tests/machine_tests.cpp)
    target_link_libraries(machine_tests PRIVATE isa_machine)
    add_test(NAME machine_tests COMMAND machine_tests)

    add_executable(config_tests tests/config_tests.cpp)
    target_link_libraries(config_tests PRIVATE isa_machine)
    add_test(NAME config_tests COMMAND config_tests)

    add_executable(pipeline_tests tests/pipeline_tests.cpp)
    target_link_libraries(pipeline_tests PRIVATE isa_machine Threads::Threads)
    add_test(NAME pipeline_tests COMMAND pipeline_tests)

    add_executable(mmu_tests tests/mmu_tests.cpp)
    target_link_libraries(mmu_tests PRIVATE isa_machine Threads::Threads)
    add_test(NAME mmu_tests COMMAND mmu_tests)

    add_executable(cache_tests tests/cache_tests.cpp)
    target_link_libraries(cache_tests PRIVATE isa_machine Threads::Threads)
    add_test(NAME cache_tests COMMAND cache_tests)

    add_executable(elf_tests tests/elf_tests.cpp)
    target_link_libraries(elf_tests PRIVATE isa_machine Threads::Threads)
    add_test(NAME elf_tests COMMAND elf_tests)
endif()
