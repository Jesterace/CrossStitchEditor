cmake_minimum_required(VERSION 3.20)

project(CrossStitchEditor VERSION 0.7.00 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

qt_standard_project_setup()

qt_add_executable(crossstitcheditor
    src/main.cpp
    src/MainWindow.cpp
    src/MainWindow.h
    src/StitchCanvas.cpp
    src/StitchCanvas.h
)

target_link_libraries(crossstitcheditor PRIVATE Qt6::Widgets)
