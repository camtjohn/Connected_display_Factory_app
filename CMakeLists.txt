# Top-level CMakeLists.txt for Factory App

cmake_minimum_required(VERSION 3.16)

# Set project name
set(PROJECT_NAME "factory_app")

# Include ESP-IDF build system
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(${PROJECT_NAME})

# Set custom partition table
set(PARTITION_CSV_PATH "${CMAKE_SOURCE_DIR}/partitions.csv")
