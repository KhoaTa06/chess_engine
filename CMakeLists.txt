cmake_minimum_required(VERSION 3.20)

project(chess_engine LANGUAGES CXX)

add_library(chess_engine_options INTERFACE)
target_compile_features(chess_engine_options INTERFACE cxx_std_20)

target_compile_options(chess_engine_options INTERFACE
    "$<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive->"
    "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall;-Wextra;-Wpedantic;-Wconversion;-Wshadow>"
)

add_library(chess_core src/chess.cpp)
target_include_directories(chess_core PUBLIC include)
target_link_libraries(chess_core PUBLIC chess_engine_options)

add_executable(chess_engine src/main.cpp)
target_link_libraries(chess_engine PRIVATE chess_core)

include(CTest)
if(BUILD_TESTING)
    add_executable(chess_tests tests/chess_tests.cpp)
    target_link_libraries(chess_tests PRIVATE chess_core)
    add_test(NAME chess_tests COMMAND chess_tests)
endif()
