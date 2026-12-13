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
    src/core/capturesequence.h
    src/core/capturesequence.cpp
    src/core/focuspeaking.h
    src/core/focuspeaking.cpp
    src/core/imagepreview.h
    src/core/imagepreview.cpp
    src/core/simulatedcamera.h
    src/core/simulatedcamera.cpp)
target_include_directories(astrosony_core PUBLIC src)
target_link_libraries(astrosony_core PUBLIC Qt6::Core Qt6::Gui)

# Point this at an extracted, locally licensed Sony SimpleCli SDK package.
# Neither the SDK nor its location belongs in the shared repository.
set(ASTROSONY_SONY_SDK_ROOT "" CACHE PATH "Extracted Sony Camera Remote SDK SimpleCli directory")
if(ASTROSONY_SONY_SDK_ROOT)
    if(NOT WIN32)
        message(FATAL_ERROR "This integration currently supports the Windows Sony SDK package only")
    endif()
    set(_sony_headers "${ASTROSONY_SONY_SDK_ROOT}/app/CRSDK")
    set(_sony_runtime "${ASTROSONY_SONY_SDK_ROOT}/external/crsdk")
    if(NOT EXISTS "${_sony_headers}/CameraRemote_SDK.h" OR
       NOT EXISTS "${_sony_runtime}/Cr_Core.lib" OR
       NOT EXISTS "${_sony_runtime}/Cr_Core.dll" OR
       NOT EXISTS "${_sony_runtime}/CrAdapter/Cr_PTP_USB.dll" OR
       NOT EXISTS "${_sony_runtime}/CrAdapter/libusb-1.0.dll")
        message(FATAL_ERROR "Sony SDK root must contain SimpleCli app/CRSDK and external/crsdk")
    endif()
    target_sources(astrosony_core PRIVATE src/core/sonycamera.h src/core/sonycamera.cpp
        src/core/sonypropertyvalues.h src/core/sonypropertyvalues.cpp
        src/core/sonymedia.h src/core/sonymedia.cpp
        src/core/sonymediasession.h src/core/sonymediasession.cpp)
    target_include_directories(astrosony_core PRIVATE "${_sony_headers}")
    target_compile_definitions(astrosony_core PUBLIC ASTROSONY_HAS_SONY_SDK=1)
    target_link_libraries(astrosony_core PUBLIC Qt6::Gui PRIVATE "${_sony_runtime}/Cr_Core.lib")
endif()

add_executable(AstroSony WIN32
    src/app/main.cpp
    src/app/mainwindow.h
    src/app/mainwindow.cpp
    src/app/imageviewer.h
    src/app/imageviewer.cpp
    src/app/inspectioncontrols.h
    src/app/inspectioncontrols.cpp
    src/app/style.h)
target_link_libraries(AstroSony PRIVATE astrosony_core Qt6::Gui Qt6::Widgets)

# This manually invoked utility uses the actual SDK backend and is deliberately
# not registered with CTest. It performs no camera operations unless explicitly
# acknowledged on its command line.
if(ASTROSONY_SONY_SDK_ROOT)
    add_executable(astrosony_hardware_test tools/hardwaretest.cpp)
    target_link_libraries(astrosony_hardware_test PRIVATE astrosony_core Qt6::Core)
    set_target_properties(astrosony_hardware_test PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/hardware-test")
endif()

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
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_qt(astrosony_hardware_test)
    endif()
    if(ASTROSONY_SONY_SDK_ROOT)
        function(astrosony_deploy_sony target)
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${target}>/CrAdapter"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${_sony_runtime}/Cr_Core.dll" "$<TARGET_FILE_DIR:${target}>"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${_sony_runtime}/CrAdapter/Cr_PTP_USB.dll" "${_sony_runtime}/CrAdapter/libusb-1.0.dll"
                    "$<TARGET_FILE_DIR:${target}>/CrAdapter"
                COMMENT "Deploying locally supplied Sony USB SDK runtime"
                VERBATIM)
        endfunction()
        astrosony_deploy_sony(AstroSony)
        astrosony_deploy_sony(astrosony_hardware_test)
    endif()
endif()

if(BUILD_TESTING)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
