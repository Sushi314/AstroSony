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

# Deploy the matching Qt runtime alongside each Windows executable so the
# application and tests do not depend on a Qt installation being on PATH.
if(WIN32)
    get_filename_component(_qt_bin_dir "${Qt6Core_DIR}/../../../bin" ABSOLUTE)
    find_program(ASTROSONY_WINDEPLOYQT windeployqt HINTS "${_qt_bin_dir}"
                 NO_DEFAULT_PATH REQUIRED)
    find_program(ASTROSONY_QTPATHS qtpaths HINTS "${_qt_bin_dir}"
                 NO_DEFAULT_PATH REQUIRED)

    function(astrosony_deploy_qt target)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${ASTROSONY_WINDEPLOYQT}"
                "$<IF:$<CONFIG:Debug>,--debug,--release>"
                --no-translations --no-compiler-runtime
                --qtpaths "${ASTROSONY_QTPATHS}" "$<TARGET_FILE:${target}>"
            COMMENT "Deploying Qt runtime for ${target}"
            VERBATIM)
    endfunction()
    astrosony_deploy_qt(AstroSony)
endif()

if(BUILD_TESTING)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
