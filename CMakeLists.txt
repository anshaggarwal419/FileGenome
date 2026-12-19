
cmake_minimum_required(VERSION 3.20)

project(FileGenome VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Find external libraries
find_package(OpenSSL REQUIRED COMPONENTS Crypto)

find_package(OpenCV REQUIRED COMPONENTS
    core
    imgproc
    imgcodecs
)

find_package(Threads REQUIRED)

find_package(SQLite3 REQUIRED)

# Support older CMake SQLite target naming
if(NOT TARGET SQLite3::SQLite3)
    add_library(SQLite3::SQLite3 ALIAS SQLite::SQLite3)
endif()

# Main executable
add_executable(filegenome

    engine/src/main.cpp
    engine/src/Scanner.cpp
    engine/src/Analyzer.cpp
    engine/src/DuplicateFinder.cpp
    engine/src/ImageAnalyzer.cpp
    engine/src/BKTree.cpp
    engine/src/RelationshipGraph.cpp
    engine/src/ThreadPool.cpp
    engine/src/Database.cpp

)

target_include_directories(filegenome PRIVATE

    engine/include
    ${OpenCV_INCLUDE_DIRS}

)

target_link_libraries(filegenome PRIVATE

    OpenSSL::Crypto
    ${OpenCV_LIBS}
    Threads::Threads
    SQLite3::SQLite3

)

# Automated testing
enable_testing()

add_executable(thread_pool_test

    tests/thread_pool_test.cpp
    engine/src/ThreadPool.cpp

)

target_include_directories(
    thread_pool_test PRIVATE engine/include
)

target_link_libraries(
    thread_pool_test PRIVATE Threads::Threads
)

add_test(
    NAME thread_pool_test
    COMMAND thread_pool_test
)
