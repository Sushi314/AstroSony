cmake_minimum_required(VERSION 3.21)
project(AstroSony VERSION 0.2.0 LANGUAGES CXX)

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

# Point this at a locally licensed Linux distribution, or extracted SimpleCli.
# Neither the SDK nor its location belongs in the shared repository.
set(ASTROSONY_SONY_DISTRIBUTION_ROOT "" CACHE PATH "Sony SDK distribution directory containing SimpleCli.zip")
set(ASTROSONY_SONY_SDK_ROOT "" CACHE PATH "Extracted Sony Camera Remote SDK SimpleCli directory")
set(ASTROSONY_SONY_OSS_ROOT "" CACHE PATH "Sony SDK SourceCodeOfOpenSourceSoftware directory")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND ASTROSONY_SONY_DISTRIBUTION_ROOT)
    set(_sony_archive "${ASTROSONY_SONY_DISTRIBUTION_ROOT}/SimpleCli.zip")
    if(NOT EXISTS "${_sony_archive}")
        message(FATAL_ERROR "Sony SDK distribution must contain SimpleCli.zip")
    endif()
    set(_sony_extracted "${CMAKE_BINARY_DIR}/sony-sdk")
    file(SHA256 "${_sony_archive}" _sony_archive_hash)
    if(EXISTS "${_sony_extracted}/.archive-sha256")
        file(READ "${_sony_extracted}/.archive-sha256" _sony_previous_hash)
    endif()
    if(NOT _sony_archive_hash STREQUAL _sony_previous_hash OR
       NOT EXISTS "${_sony_extracted}/app/CRSDK/CameraRemote_SDK.h")
        file(MAKE_DIRECTORY "${_sony_extracted}")
        file(ARCHIVE_EXTRACT INPUT "${_sony_archive}" DESTINATION "${_sony_extracted}")
        file(WRITE "${_sony_extracted}/.archive-sha256" "${_sony_archive_hash}")
    endif()
    set(ASTROSONY_SONY_SDK_ROOT "${_sony_extracted}")
    set(ASTROSONY_SONY_OSS_ROOT "${ASTROSONY_SONY_DISTRIBUTION_ROOT}/SourceCodeOfOpenSourceSoftware")
endif()
if(ASTROSONY_SONY_SDK_ROOT)
    set(_sony_headers "${ASTROSONY_SONY_SDK_ROOT}/app/CRSDK")
    set(_sony_runtime "${ASTROSONY_SONY_SDK_ROOT}/external/crsdk")
    if(NOT EXISTS "${_sony_headers}/CameraRemote_SDK.h")
        message(FATAL_ERROR "Sony SDK root must contain SimpleCli app/CRSDK and external/crsdk")
    endif()
    if(WIN32)
        if(NOT EXISTS "${_sony_runtime}/Cr_Core.lib" OR
           NOT EXISTS "${_sony_runtime}/Cr_Core.dll" OR
           NOT EXISTS "${_sony_runtime}/CrAdapter/Cr_PTP_USB.dll" OR
           NOT EXISTS "${_sony_runtime}/CrAdapter/libusb-1.0.dll")
            message(FATAL_ERROR "Sony SDK root must contain the Windows x64 SimpleCli runtime")
        endif()
        set(_sony_core_library "${_sony_runtime}/Cr_Core.lib")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
            message(FATAL_ERROR "The Linux Sony SDK integration currently targets x86-64 only")
        endif()
        # Do not accidentally link a globally installed, mismatched SDK.
        find_library(_sony_core_library NAMES Cr_Core HINTS "${_sony_runtime}"
                     NO_DEFAULT_PATH NO_CACHE)
        if(NOT _sony_core_library OR NOT IS_DIRECTORY "${_sony_runtime}/CrAdapter")
            message(FATAL_ERROR "Sony SDK root must contain the Linux x86-64 SimpleCli runtime and CrAdapter")
        endif()
        find_package(Threads REQUIRED)
    else()
        message(FATAL_ERROR "Sony SDK integration is supported on Windows and Linux x86-64")
    endif()
    target_sources(astrosony_core PRIVATE src/core/sonycamera.h src/core/sonycamera.cpp
        src/core/sonypropertyvalues.h src/core/sonypropertyvalues.cpp
        src/core/sonymedia.h src/core/sonymedia.cpp
        src/core/sonymediasession.h src/core/sonymediasession.cpp)
    target_include_directories(astrosony_core PRIVATE "${_sony_headers}")
    target_compile_definitions(astrosony_core PUBLIC ASTROSONY_HAS_SONY_SDK=1)
    target_link_libraries(astrosony_core PUBLIC Qt6::Gui PRIVATE "${_sony_core_library}")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Match the official SimpleCli build's signed-char ABI expectation.
        target_compile_options(astrosony_core PRIVATE -fsigned-char)
        target_link_libraries(astrosony_core PRIVATE Threads::Threads)
    endif()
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

# The official Linux SimpleCli package places Cr_Core and CrAdapter alongside
# each executable. Stage the locally supplied runtime into build directories;
# this does not copy it into the source tree or a distributable package.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND ASTROSONY_SONY_SDK_ROOT)
    function(astrosony_deploy_sony_linux target)
        set_property(TARGET ${target} APPEND PROPERTY BUILD_RPATH "$ORIGIN")
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${_sony_runtime}" "$<TARGET_FILE_DIR:${target}>"
            COMMENT "Staging locally supplied Sony Linux SDK runtime for ${target}"
            VERBATIM)
    endfunction()
    astrosony_deploy_sony_linux(AstroSony)
    astrosony_deploy_sony_linux(astrosony_hardware_test)
    # The old-style RPATH is inherited by dlopen-loaded Sony transports and
    # their dependencies (RUNPATH does not propagate to indirect libraries).
    target_link_options(AstroSony PRIVATE "LINKER:--disable-new-dtags")
    target_link_options(astrosony_hardware_test PRIVATE "LINKER:--disable-new-dtags")

    include(cmake/Indi.cmake)
    find_library(LIBRAW raw_r REQUIRED)
    find_library(CFITSIO cfitsio REQUIRED)
    find_package(Qt6 REQUIRED COMPONENTS Concurrent)
    add_library(astrosony_fits STATIC src/indi/fits.cpp)
    target_include_directories(astrosony_fits PUBLIC src)
    target_link_libraries(astrosony_fits PUBLIC Qt6::Gui PRIVATE ${LIBRAW} ${CFITSIO})

    function(astrosony_indi target backend)
        add_executable(${target} ${PROJECT_SOURCE_DIR}/src/indi/driver.cpp)
        target_include_directories(${target} SYSTEM PRIVATE "${_indi_headers}")
        target_link_libraries(${target} PRIVATE ${backend} astrosony_fits Qt6::Concurrent "${_indi_real}")
    endfunction()
    astrosony_indi(indi_astrosony astrosony_core)
    set_target_properties(indi_astrosony PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/indi")
    astrosony_deploy_sony_linux(indi_astrosony)
    target_link_options(indi_astrosony PRIVATE "LINKER:--disable-new-dtags")

    # INDI needs libusb-1.0.so.0 at startup. Sony later dlopens its own
    # CrAdapter/libusb-1.0.so. Mixing them lets one free the other's devices
    # during enumeration. Resolve both names to one inode in this driver only.
    if(NOT EXISTS "${_sony_runtime}/CrAdapter/libusb-1.0.so")
        message(FATAL_ERROR "The Sony Linux USB runtime is missing from CrAdapter.")
    endif()
    set_property(TARGET indi_astrosony APPEND PROPERTY BUILD_RPATH "$ORIGIN/indi-usb")
    add_custom_command(TARGET indi_astrosony POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:indi_astrosony>/indi-usb"
        COMMAND "${CMAKE_COMMAND}" -E create_symlink "../CrAdapter/libusb-1.0.so"
                "$<TARGET_FILE_DIR:indi_astrosony>/indi-usb/libusb-1.0.so.0"
        VERBATIM)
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

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(packaging/debian/package.cmake)
endif()
