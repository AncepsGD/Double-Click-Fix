cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 20)

project(DoubleClickFix)

add_subdirectory($ENV{GEODE_SDK} geode)

add_library(${PROJECT_NAME} SHARED src/main.cpp)

setup_geode_mod(${PROJECT_NAME})
