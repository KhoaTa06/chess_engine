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

find_package(Threads REQUIRED)
add_executable(chess_engine_uci src/uci_main.cpp src/analysis.cpp)
target_link_libraries(chess_engine_uci PRIVATE chess_core Threads::Threads)

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME rules_and_perft COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_rules.py" $<TARGET_FILE:chess_engine_uci>)
        add_test(NAME search_and_interfaces COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_interfaces.py" $<TARGET_FILE:chess_engine_uci> $<TARGET_FILE:chess_engine>)
        add_test(NAME experiments COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_tools.py")
    endif()
endif()
