cmake_minimum_required(VERSION 3.25)
project(retro_lpf VERSION 0.0.1 LANGUAGES CXX)

set(VST3_SDK_DIR "" CACHE PATH "VST3 SDK の置き場所")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_subdirectory(plugin)
