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
    src/core/focusmeasurement.h
    src/core/focusmeasurement.cpp
    src/core/fitswriter.h
    src/core/fitswriter.cpp
    src/core/focusprocessor.h
    src/core/focusprocessor.cpp
    src/core/imageanalysis.h
    src/core/imageanalysis.cpp
    src/core/imagepreview.h
    src/core/imagepreview.cpp
    src/core/rawimageloader.h
    src/core/rawimageloader.cpp
    src/core/simulatedcamera.h
    src/core/simulatedcamera.cpp)
target_include_directories(astrosony_core PUBLIC src)
target_link_libraries(astrosony_core PUBLIC Qt6::Core Qt6::Gui)

# Optional FITS support. Package paths may be provided by a local CMake cache
# or dependency manager; they are never embedded in the shared sources.
find_path(ASTROSONY_CFITSIO_INCLUDE_DIR fitsio.h)
find_library(ASTROSONY_CFITSIO_LIBRARY NAMES cfitsio)
set(ASTROSONY_CFITSIO_RUNTIME "" CACHE FILEPATH "Windows CFITSIO DLL for deployment")
if(ASTROSONY_CFITSIO_INCLUDE_DIR AND ASTROSONY_CFITSIO_LIBRARY)
    target_include_directories(astrosony_core PRIVATE "${ASTROSONY_CFITSIO_INCLUDE_DIR}")
    target_link_libraries(astrosony_core PRIVATE "${ASTROSONY_CFITSIO_LIBRARY}")
    target_compile_definitions(astrosony_core PUBLIC ASTROSONY_HAS_CFITSIO=1)
endif()

# Optional system LibRaw, or a separately built local installation. No SDK or
# dependency paths are hard-coded; simulator-only builds remain usable.
set(ASTROSONY_LIBRAW_ROOT "" CACHE PATH "LibRaw installation or build root")
find_path(ASTROSONY_LIBRAW_INCLUDE_DIR NAMES libraw/libraw.h HINTS "${ASTROSONY_LIBRAW_ROOT}" "${ASTROSONY_LIBRAW_ROOT}/include")
find_library(ASTROSONY_LIBRAW_LIBRARY NAMES raw_r raw libraw HINTS "${ASTROSONY_LIBRAW_ROOT}/lib")
if(ASTROSONY_LIBRAW_INCLUDE_DIR AND ASTROSONY_LIBRAW_LIBRARY)
    target_compile_definitions(astrosony_core PUBLIC ASTROSONY_HAS_LIBRAW=1)
    target_include_directories(astrosony_core PRIVATE "${ASTROSONY_LIBRAW_INCLUDE_DIR}")
    target_link_libraries(astrosony_core PRIVATE "${ASTROSONY_LIBRAW_LIBRARY}")
    if(WIN32)
        find_file(ASTROSONY_LIBRAW_DLL NAMES libraw.dll raw.dll HINTS "${ASTROSONY_LIBRAW_ROOT}/bin")
        if(NOT ASTROSONY_LIBRAW_DLL)
            message(FATAL_ERROR "LibRaw was found but its Windows runtime DLL was not found. Set ASTROSONY_LIBRAW_DLL.")
        endif()
    endif()
    message(STATUS "Full-resolution RAW decoding enabled: ${ASTROSONY_LIBRAW_LIBRARY}")
elseif(ASTROSONY_LIBRAW_ROOT)
    message(FATAL_ERROR "ASTROSONY_LIBRAW_ROOT does not contain the LibRaw headers and library")
else()
    message(STATUS "LibRaw not found; full-resolution RAW decoding disabled")
endif()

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
    src/app/focuswidget.h
    src/app/focuswidget.cpp
    src/app/inspectioncontrols.h
    src/app/inspectioncontrols.cpp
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
        if(ASTROSONY_LIBRAW_DLL)
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ASTROSONY_LIBRAW_DLL}" "$<TARGET_FILE_DIR:${target}>"
                COMMENT "Deploying LibRaw runtime" VERBATIM)
        endif()
        if(ASTROSONY_CFITSIO_RUNTIME)
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ASTROSONY_CFITSIO_RUNTIME}" "$<TARGET_FILE_DIR:${target}>"
                COMMENT "Deploying CFITSIO runtime" VERBATIM)
        endif()
    endfunction()
    astrosony_deploy_qt(AstroSony)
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
    endif()
endif()

if(BUILD_TESTING)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
