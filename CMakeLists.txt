cmake_minimum_required(VERSION 3.20)

project(CrossStitchEditor VERSION 0.25 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Svg PrintSupport)

qt_standard_project_setup()

qt_add_executable(crossstitcheditor
    src/main.cpp
    src/AddColorDialog.cpp
    src/AddColorDialog.h
    src/DmcColorDatabase.cpp
    src/DmcColorDatabase.h
    src/ImportImageDialog.cpp
    src/ImportImageDialog.h
    src/MainWindow.cpp
    src/MainWindow.h
    src/PdfExporter.cpp
    src/PdfExporter.h
    src/StitchSymbolRenderer.cpp
    src/StitchSymbolRenderer.h
    src/StitchCanvas.cpp
    src/StitchCanvas.h
)

qt_add_resources(crossstitcheditor "app_icons"
    PREFIX "/"
    FILES
        resources/icons/eraser.svg
        resources/icons/fill.svg
        resources/icons/move.svg
        resources/icons/pencil.svg
        resources/icons/select.svg
        assets/fonts/JesterStitchSymbols.ttf
        data/dmc_colors.tsv
)

target_link_libraries(crossstitcheditor PRIVATE Qt6::Widgets Qt6::Svg Qt6::PrintSupport)
