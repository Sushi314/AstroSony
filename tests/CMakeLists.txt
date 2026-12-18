add_executable(test_simulatedcamera test_simulatedcamera.cpp)
target_link_libraries(test_simulatedcamera PRIVATE astrosony_core Qt6::Test)
if(WIN32)
    # Each deployment needs its own directory when targets build in parallel.
    set_target_properties(test_simulatedcamera PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/simulatedcamera")
    astrosony_deploy_qt(test_simulatedcamera)
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_sony(test_simulatedcamera)
    endif()
endif()
add_test(NAME simulatedcamera COMMAND test_simulatedcamera)

add_executable(test_capturefilename test_capturefilename.cpp ../src/core/capturefilename.h)
target_include_directories(test_capturefilename PRIVATE ../src)
target_link_libraries(test_capturefilename PRIVATE Qt6::Core Qt6::Test)
if(WIN32)
    set_target_properties(test_capturefilename PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/capturefilename")
    astrosony_deploy_qt(test_capturefilename)
endif()
add_test(NAME capturefilename COMMAND test_capturefilename)

add_executable(test_capturesequence test_capturesequence.cpp)
target_link_libraries(test_capturesequence PRIVATE astrosony_core Qt6::Test)
if(WIN32)
    set_target_properties(test_capturesequence PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/capturesequence")
    astrosony_deploy_qt(test_capturesequence)
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_sony(test_capturesequence)
    endif()
endif()
add_test(NAME capturesequence COMMAND test_capturesequence)

add_executable(test_focuspeaking test_focuspeaking.cpp)
target_link_libraries(test_focuspeaking PRIVATE astrosony_core Qt6::Test)
if(WIN32)
    set_target_properties(test_focuspeaking PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/focuspeaking")
    astrosony_deploy_qt(test_focuspeaking)
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_sony(test_focuspeaking)
    endif()
endif()
add_test(NAME focuspeaking COMMAND test_focuspeaking)

add_executable(test_bulbexposuretimer test_bulbexposuretimer.cpp ../src/core/bulbexposuretimer.h)
target_include_directories(test_bulbexposuretimer PRIVATE ../src)
target_link_libraries(test_bulbexposuretimer PRIVATE Qt6::Core Qt6::Test)
if(WIN32)
    set_target_properties(test_bulbexposuretimer PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bulbtimer")
    astrosony_deploy_qt(test_bulbexposuretimer)
endif()
add_test(NAME bulbexposuretimer COMMAND test_bulbexposuretimer)

add_executable(test_imagepreview test_imagepreview.cpp)
target_link_libraries(test_imagepreview PRIVATE astrosony_core Qt6::Gui Qt6::Test)
if(WIN32)
    set_target_properties(test_imagepreview PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imagepreview")
    astrosony_deploy_qt(test_imagepreview)
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_sony(test_imagepreview)
    endif()
endif()
add_test(NAME imagepreview COMMAND test_imagepreview)

add_executable(test_sonypropertyvalues test_sonypropertyvalues.cpp
    ../src/core/sonypropertyvalues.cpp ../src/core/sonypropertyvalues.h)
target_include_directories(test_sonypropertyvalues PRIVATE ../src)
target_link_libraries(test_sonypropertyvalues PRIVATE Qt6::Core Qt6::Test)
if(WIN32)
    set_target_properties(test_sonypropertyvalues PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sonypropertyvalues")
    astrosony_deploy_qt(test_sonypropertyvalues)
endif()
add_test(NAME sonypropertyvalues COMMAND test_sonypropertyvalues)

add_executable(test_mainwindow
    test_mainwindow.cpp
    ../src/app/mainwindow.cpp
    ../src/app/mainwindow.h
    ../src/app/imageviewer.cpp ../src/app/imageviewer.h
    ../src/app/inspectioncontrols.cpp ../src/app/inspectioncontrols.h)
target_link_libraries(test_mainwindow PRIVATE astrosony_core Qt6::Widgets Qt6::Test)
if(WIN32)
    set_target_properties(test_mainwindow PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mainwindow")
    astrosony_deploy_qt(test_mainwindow)
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_sony(test_mainwindow)
    endif()
endif()
add_test(NAME mainwindow COMMAND test_mainwindow)

# Compile the real backend against the SDK declarations, but replace the SDK
# binary with a test-only fake. This never accesses physical cameras.
if((WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux") AND ASTROSONY_SONY_SDK_ROOT)
    add_library(fake_sony_sdk SHARED fake_sony_sdk.cpp fake_sony_properties.cpp)
    target_include_directories(fake_sony_sdk PRIVATE "${_sony_headers}")
    target_compile_definitions(fake_sony_sdk PRIVATE CR_SDK_EXPORTS)
    if(WIN32)
        target_compile_definitions(fake_sony_sdk PRIVATE UNICODE _UNICODE)
    else()
        find_package(Threads REQUIRED)
        target_link_libraries(fake_sony_sdk PRIVATE Threads::Threads)
    endif()
    set_target_properties(fake_sony_sdk PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sony")

    add_executable(test_sonycamera
        test_sonycamera.cpp
        ../src/core/camerabackend.h
        ../src/core/sonycamera.h
        ../src/core/sonycamera.cpp
        ../src/core/sonypropertyvalues.h ../src/core/sonypropertyvalues.cpp
        ../src/core/sonymedia.h ../src/core/sonymedia.cpp
        ../src/core/sonymediasession.h ../src/core/sonymediasession.cpp)
    target_include_directories(test_sonycamera PRIVATE ../src "${_sony_headers}")
    target_link_libraries(test_sonycamera PRIVATE fake_sony_sdk Qt6::Core Qt6::Gui Qt6::Test)
    set_target_properties(test_sonycamera PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sony")
    if(WIN32)
        astrosony_deploy_qt(test_sonycamera)
    endif()
    add_test(NAME sonycamera_fake COMMAND test_sonycamera)

    add_executable(test_sonyproperties test_sonyproperties.cpp
        ../src/core/camerabackend.h ../src/core/sonycamera.h ../src/core/sonycamera.cpp
        ../src/core/sonypropertyvalues.h ../src/core/sonypropertyvalues.cpp
        ../src/core/sonymedia.h ../src/core/sonymedia.cpp
        ../src/core/sonymediasession.h ../src/core/sonymediasession.cpp)
    target_include_directories(test_sonyproperties PRIVATE ../src "${_sony_headers}")
    target_link_libraries(test_sonyproperties PRIVATE fake_sony_sdk Qt6::Gui Qt6::Test)
    set_target_properties(test_sonyproperties PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sonyproperties")
    if(WIN32)
        add_custom_command(TARGET test_sonyproperties POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:fake_sony_sdk>" "$<TARGET_FILE_DIR:test_sonyproperties>"
            VERBATIM)
        astrosony_deploy_qt(test_sonyproperties)
    endif()
    add_test(NAME sonyproperties_fake COMMAND test_sonyproperties)

    # Exercise the window against the same fake SDK, never the real hardware.
    add_executable(test_sonywindow
        test_sonywindow.cpp
        ../src/app/mainwindow.cpp ../src/app/mainwindow.h
        ../src/app/imageviewer.cpp ../src/app/imageviewer.h
        ../src/app/inspectioncontrols.cpp ../src/app/inspectioncontrols.h
        ../src/core/camerabackend.h
        ../src/core/simulatedcamera.cpp ../src/core/simulatedcamera.h
        ../src/core/capturesequence.cpp ../src/core/capturesequence.h
        ../src/core/focuspeaking.cpp ../src/core/focuspeaking.h
        ../src/core/imagepreview.cpp ../src/core/imagepreview.h
        ../src/core/sonycamera.cpp ../src/core/sonycamera.h
        ../src/core/sonypropertyvalues.cpp ../src/core/sonypropertyvalues.h
        ../src/core/sonymedia.h ../src/core/sonymedia.cpp
        ../src/core/sonymediasession.h ../src/core/sonymediasession.cpp)
    target_include_directories(test_sonywindow PRIVATE ../src "${_sony_headers}")
    target_compile_definitions(test_sonywindow PRIVATE ASTROSONY_HAS_SONY_SDK=1)
    target_link_libraries(test_sonywindow PRIVATE fake_sony_sdk Qt6::Widgets Qt6::Test)
    set_target_properties(test_sonywindow PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sonywindow")
    if(WIN32)
        add_custom_command(TARGET test_sonywindow POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:fake_sony_sdk>" "$<TARGET_FILE_DIR:test_sonywindow>"
            VERBATIM)
        astrosony_deploy_qt(test_sonywindow)
    endif()
    add_test(NAME sonywindow_fake COMMAND test_sonywindow)

    add_executable(test_sonymedia test_sonymedia.cpp
        ../src/core/sonymedia.h ../src/core/sonymedia.cpp
        ../src/core/sonymediasession.h ../src/core/sonymediasession.cpp)
    target_include_directories(test_sonymedia PRIVATE ../src "${_sony_headers}")
    target_link_libraries(test_sonymedia PRIVATE fake_sony_sdk Qt6::Gui Qt6::Test)
    set_target_properties(test_sonymedia PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sonymedia")
    if(WIN32)
        add_custom_command(TARGET test_sonymedia POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:fake_sony_sdk>" "$<TARGET_FILE_DIR:test_sonymedia>"
            VERBATIM)
        astrosony_deploy_qt(test_sonymedia)
    endif()
    add_test(NAME sonymedia_fake COMMAND test_sonymedia)
endif()

add_executable(test_imageviewer test_imageviewer.cpp ../src/app/imageviewer.cpp ../src/app/imageviewer.h)
target_include_directories(test_imageviewer PRIVATE ../src)
target_link_libraries(test_imageviewer PRIVATE Qt6::Widgets Qt6::Test)
if(WIN32)
    set_target_properties(test_imageviewer PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imageviewer")
    astrosony_deploy_qt(test_imageviewer)
endif()
add_test(NAME imageviewer COMMAND test_imageviewer)

if(TARGET indi_astrosony)
    find_package(Qt6 REQUIRED COMPONENTS Network)
    if(NOT EXISTS "${_indi_usr}/bin/indiserver")
        message(FATAL_ERROR "The INDI transport test requires the target's indi-bin package.")
    endif()
    add_library(indi_test_camera STATIC fake_sony_sdk.cpp fake_sony_properties.cpp
        ../src/core/camerabackend.h ../src/core/sonycamera.cpp
        ../src/core/sonypropertyvalues.cpp ../src/core/sonymedia.cpp ../src/core/sonymediasession.cpp)
    target_compile_definitions(indi_test_camera PRIVATE ASTROSONY_INDI_FIXTURE CR_SDK_EXPORTS)
    target_include_directories(indi_test_camera PUBLIC ../src PRIVATE "${_sony_headers}")
    target_link_libraries(indi_test_camera PUBLIC Qt6::Gui)
    astrosony_indi(indi_test_driver indi_test_camera)
    add_executable(test_indi test_indi.cpp)
    target_link_libraries(test_indi PRIVATE Qt6::Test Qt6::Network ${CFITSIO} ${LIBRAW})
    add_test(NAME indi_transport COMMAND test_indi)
    add_test(NAME indi_usb_linkage COMMAND "${CMAKE_COMMAND}"
        "-DDRIVER=$<TARGET_FILE:indi_astrosony>" -P "${CMAKE_CURRENT_SOURCE_DIR}/indi_usb_linkage.cmake")
    set_tests_properties(indi_transport PROPERTIES TIMEOUT 90)
    if(NOT ASTROSONY_INDI_ROOT STREQUAL "/")
        # Exercise the staged server and its libraries only in this test.
        set_tests_properties(indi_transport PROPERTIES
            ENVIRONMENT "PATH=${_indi_usr}/bin:$ENV{PATH};LD_LIBRARY_PATH=${_indi_libdir}")
    endif()
    set_tests_properties(indi_transport sonycamera_fake sonyproperties_fake sonywindow_fake
                         PROPERTIES RESOURCE_LOCK sony_fake_usb)
endif()
