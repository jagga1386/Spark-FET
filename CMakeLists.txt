cmake_minimum_required(VERSION 3.22)

# Universal binary (Apple Silicon + Intel) on macOS
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()

project(SparkPlugins VERSION 1.0.0)

# Each folder is a standalone project too; JUCE is downloaded once and shared.
add_subdirectory(DepthPanner)
add_subdirectory(SparkFET)
add_subdirectory(SparkVintageEQ)
add_subdirectory(SparkMasterCheck)
add_subdirectory(SparkTune)
