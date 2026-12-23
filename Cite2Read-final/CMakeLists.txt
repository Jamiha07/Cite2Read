# CMakeLists.txt
# Tells CMake (and Visual Studio) how to build the project.

cmake_minimum_required(VERSION 3.15)
project(cite2read LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# If nobody chose Debug or Release, use Release (fast). Needed for honest speed tests.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# The "core": all the real code. The program and every test use it.
add_library(cite2read_core STATIC
    src/loader.cpp
    src/text_analyzer.cpp
    src/inverted_index.cpp
    src/search_engine.cpp
    src/citation_graph.cpp
    src/pagerank.cpp
    src/reading_order.cpp
    src/suggester.cpp
    src/author_graph.cpp
    src/narrow_by.cpp
    src/topics.cpp
    src/web_api.cpp
)
target_include_directories(cite2read_core PUBLIC src)

# The main program
add_executable(cite2read src/main.cpp)
target_link_libraries(cite2read PRIVATE cite2read_core)

# So the program can find data/papers.tsv no matter where Visual Studio puts the .exe
target_compile_definitions(cite2read PRIVATE DATA_DIR="${CMAKE_SOURCE_DIR}/data")

# The web version: a small local web server plus the page in web/index.html.
# The web library (third_party/httplib.h, MIT license) is only used here, for the network part.
find_package(Threads REQUIRED)
add_executable(cite2read_server src/server_main.cpp)
target_link_libraries(cite2read_server PRIVATE cite2read_core Threads::Threads)
target_include_directories(cite2read_server SYSTEM PRIVATE third_party)
target_compile_definitions(cite2read_server PRIVATE
    DATA_DIR="${CMAKE_SOURCE_DIR}/data"
    WEB_DIR="${CMAKE_SOURCE_DIR}/web")
if(MSVC)
    target_compile_options(cite2read_server PRIVATE /bigobj)
elseif(WIN32)
    target_link_libraries(cite2read_server PRIVATE ws2_32)
endif()

# Benchmarks (Step 18): our structures against the standard ones. Run it in a RELEASE build.
add_executable(cite2read_bench bench/benchmark.cpp)
target_link_libraries(cite2read_bench PRIVATE cite2read_core)
target_compile_definitions(cite2read_bench PRIVATE DATA_DIR="${CMAKE_SOURCE_DIR}/data")

# Tests: one small program per part. To add a test, add its name to this list.
enable_testing()
set(TEST_NAMES hash_table text_analyzer inverted_index loader min_heap merge_sort search_engine citation_graph avl_tree pagerank reading_order suggester author_graph narrow_by_topics json_writer web_api)
foreach(name ${TEST_NAMES})
    add_executable(test_${name} tests/test_${name}.cpp)
    target_link_libraries(test_${name} PRIVATE cite2read_core)
    target_include_directories(test_${name} PRIVATE tests)
    target_compile_definitions(test_${name} PRIVATE DATA_DIR="${CMAKE_SOURCE_DIR}/data")
    add_test(NAME ${name} COMMAND test_${name})
endforeach()

# Show more warnings: they catch real bugs early.
foreach(target cite2read_core cite2read cite2read_server cite2read_bench)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()
foreach(name ${TEST_NAMES})
    if(MSVC)
        target_compile_options(test_${name} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(test_${name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()
