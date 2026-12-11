cmake_minimum_required(VERSION 3.21)
project(AstroSony VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets)
include(CTest)

add_library(astrosony_core
    src/core/camerabackend.h
    src/core/simulatedcamera.h
    src/core/simulatedcamera.cpp)
target_include_directories(astrosony_core PUBLIC src)
target_link_libraries(astrosony_core PUBLIC Qt6::Core)

add_executable(AstroSony WIN32
    src/app/main.cpp
    src/app/mainwindow.h
    src/app/mainwindow.cpp
    src/app/style.h)
target_link_libraries(AstroSony PRIVATE astrosony_core Qt6::Gui Qt6::Widgets)

if(BUILD_TESTING)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
