cmake_minimum_required(VERSION 3.16)

project(key_value_db LANGUAGES CXX)

add_executable(kvdb
    main.cpp
)

target_compile_features(kvdb PRIVATE cxx_std_17)

set_target_properties(kvdb PROPERTIES
    CXX_EXTENSIONS OFF
)

target_compile_options(kvdb PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)
