cmake_minimum_required(VERSION 3.20)
project(cpp-lru-cache VERSION 1.0.0 LANGUAGES CXX)

# Set C++20 standard
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compiler flags for all configurations
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic -Werror")

# Configuration-specific flags
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g -fsanitize=address,undefined")

# Linker flags for sanitizers
set(CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO "-fsanitize=address,undefined")

# Add executables
add_executable(lru_bench src/main.cpp)
add_executable(lru_tests tests/lru_tests.cpp)

# Include directories
target_include_directories(lru_bench PRIVATE include third_party)
target_include_directories(lru_tests PRIVATE include third_party)

# Enable testing
enable_testing()
add_test(NAME lru_tests COMMAND lru_tests)

# Set target properties
set_target_properties(lru_bench PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

set_target_properties(lru_tests PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

# Python bindings (optional)
option(BUILD_PYBIND "Build Python bindings with pybind11" OFF)

if(BUILD_PYBIND)
    find_package(pybind11 QUIET)
    if(pybind11_FOUND)
        pybind11_add_module(pylru bindings/pylru.cpp)
        target_include_directories(pylru PRIVATE include)
        target_link_libraries(pylru PRIVATE pybind11::module pybind11::lto pybind11::windows_extras)
        
        # Set module properties
        set_target_properties(pylru PROPERTIES
            CXX_STANDARD 20
            CXX_STANDARD_REQUIRED ON
        )
        
        # Install Python module
        install(TARGETS pylru
            LIBRARY DESTINATION lib/python
        )
        
        message(STATUS "Python bindings enabled - building pylru module")
    else()
        message(WARNING "pybind11 not found. Install with: pip install pybind11")
        message(WARNING "Or set CMAKE_PREFIX_PATH to pybind11 installation")
    endif()
endif()

# Install targets
install(TARGETS lru_bench lru_tests
    RUNTIME DESTINATION bin
)
