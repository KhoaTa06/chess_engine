cmake_minimum_required(VERSION 3.20)

project(chess_engine LANGUAGES CXX)

add_library(chess_engine_options INTERFACE)
target_compile_features(chess_engine_options INTERFACE cxx_std_20)

target_compile_options(chess_engine_options INTERFACE
    "$<$<CXX_COMPILER_ID:MSVC>:/W4;/permissive->"
    "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall;-Wextra;-Wpedantic;-Wconversion;-Wshadow>"
)

# Add the executable and link it to chess_engine_options when the first source
# file is introduced.
