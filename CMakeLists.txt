cmake_minimum_required(VERSION 3.23)    # For the `includes` field of "CMake(User)Presets.json" version 4.
project(ffmpeg_test)


set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)


set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)


find_package(Qt6 CONFIG COMPONENTS
    Core
    Gui
    Widgets
    REQUIRED)


find_package(ffmpeg CONFIG REQUIRED)


find_package(Microsoft.GSL CONFIG REQUIRED)


add_subdirectory(src)
