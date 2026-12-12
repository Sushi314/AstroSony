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

add_executable(test_focusmeasurement test_focusmeasurement.cpp)
target_link_libraries(test_focusmeasurement PRIVATE astrosony_core Qt6::Test)
if(WIN32)
    set_target_properties(test_focusmeasurement PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/focusmeasurement")
    astrosony_deploy_qt(test_focusmeasurement)
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_sony(test_focusmeasurement)
    endif()
endif()
add_test(NAME focusmeasurement COMMAND test_focusmeasurement)

add_executable(test_fitswriter test_fitswriter.cpp)
target_link_libraries(test_fitswriter PRIVATE astrosony_core Qt6::Test)
if(ASTROSONY_CFITSIO_INCLUDE_DIR AND ASTROSONY_CFITSIO_LIBRARY)
    target_include_directories(test_fitswriter PRIVATE "${ASTROSONY_CFITSIO_INCLUDE_DIR}")
    target_link_libraries(test_fitswriter PRIVATE "${ASTROSONY_CFITSIO_LIBRARY}")
endif()
if(WIN32)
    set_target_properties(test_fitswriter PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fitswriter")
    astrosony_deploy_qt(test_fitswriter)
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_sony(test_fitswriter)
    endif()
endif()
add_test(NAME fitswriter COMMAND test_fitswriter)

add_executable(test_imageanalysis test_imageanalysis.cpp)
target_link_libraries(test_imageanalysis PRIVATE astrosony_core Qt6::Test)
if(WIN32)
    set_target_properties(test_imageanalysis PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/imageanalysis")
    astrosony_deploy_qt(test_imageanalysis)
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_sony(test_imageanalysis)
    endif()
endif()
add_test(NAME imageanalysis COMMAND test_imageanalysis)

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

add_executable(test_rawimageloader test_rawimageloader.cpp)
target_link_libraries(test_rawimageloader PRIVATE astrosony_core Qt6::Test)
if(WIN32)
    set_target_properties(test_rawimageloader PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/rawimageloader")
    astrosony_deploy_qt(test_rawimageloader)
    if(ASTROSONY_SONY_SDK_ROOT)
        astrosony_deploy_sony(test_rawimageloader)
    endif()
endif()
add_test(NAME rawimageloader COMMAND test_rawimageloader)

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
    ../src/app/focuswidget.cpp ../src/app/focuswidget.h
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
if(WIN32 AND ASTROSONY_SONY_SDK_ROOT)
    add_library(fake_sony_sdk SHARED fake_sony_sdk.cpp fake_sony_properties.cpp)
    target_include_directories(fake_sony_sdk PRIVATE "${_sony_headers}")
    target_compile_definitions(fake_sony_sdk PRIVATE CR_SDK_EXPORTS UNICODE _UNICODE)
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
    astrosony_deploy_qt(test_sonycamera)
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
    add_custom_command(TARGET test_sonyproperties POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:fake_sony_sdk>" "$<TARGET_FILE_DIR:test_sonyproperties>"
        VERBATIM)
    astrosony_deploy_qt(test_sonyproperties)
    add_test(NAME sonyproperties_fake COMMAND test_sonyproperties)

    # Exercise the window against the same fake SDK, never the real hardware.
    add_executable(test_sonywindow
        test_sonywindow.cpp
        ../src/app/mainwindow.cpp ../src/app/mainwindow.h
        ../src/app/imageviewer.cpp ../src/app/imageviewer.h
        ../src/app/focuswidget.cpp ../src/app/focuswidget.h
        ../src/app/inspectioncontrols.cpp ../src/app/inspectioncontrols.h
        ../src/core/camerabackend.h
        ../src/core/simulatedcamera.cpp ../src/core/simulatedcamera.h
        ../src/core/capturesequence.cpp ../src/core/capturesequence.h
        ../src/core/imagepreview.cpp ../src/core/imagepreview.h
        ../src/core/imageanalysis.cpp ../src/core/imageanalysis.h
        ../src/core/focusmeasurement.cpp ../src/core/focusmeasurement.h
        ../src/core/focusprocessor.cpp ../src/core/focusprocessor.h
        ../src/core/fitswriter.cpp ../src/core/fitswriter.h
        ../src/core/rawimageloader.cpp ../src/core/rawimageloader.h
        ../src/core/sonycamera.cpp ../src/core/sonycamera.h
        ../src/core/sonypropertyvalues.cpp ../src/core/sonypropertyvalues.h
        ../src/core/sonymedia.h ../src/core/sonymedia.cpp
        ../src/core/sonymediasession.h ../src/core/sonymediasession.cpp)
    target_include_directories(test_sonywindow PRIVATE ../src "${_sony_headers}")
    target_compile_definitions(test_sonywindow PRIVATE ASTROSONY_HAS_SONY_SDK=1)
    target_link_libraries(test_sonywindow PRIVATE fake_sony_sdk Qt6::Widgets Qt6::Test)
    if(ASTROSONY_LIBRAW_INCLUDE_DIR AND ASTROSONY_LIBRAW_LIBRARY)
        target_compile_definitions(test_sonywindow PRIVATE ASTROSONY_HAS_LIBRAW=1)
        target_include_directories(test_sonywindow PRIVATE "${ASTROSONY_LIBRAW_INCLUDE_DIR}")
        target_link_libraries(test_sonywindow PRIVATE "${ASTROSONY_LIBRAW_LIBRARY}")
    endif()
    if(ASTROSONY_CFITSIO_INCLUDE_DIR AND ASTROSONY_CFITSIO_LIBRARY)
        target_compile_definitions(test_sonywindow PRIVATE ASTROSONY_HAS_CFITSIO=1)
        target_include_directories(test_sonywindow PRIVATE "${ASTROSONY_CFITSIO_INCLUDE_DIR}")
        target_link_libraries(test_sonywindow PRIVATE "${ASTROSONY_CFITSIO_LIBRARY}")
    endif()
    set_target_properties(test_sonywindow PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sonywindow")
    add_custom_command(TARGET test_sonywindow POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:fake_sony_sdk>" "$<TARGET_FILE_DIR:test_sonywindow>"
        VERBATIM)
    astrosony_deploy_qt(test_sonywindow)
    add_test(NAME sonywindow_fake COMMAND test_sonywindow)

    add_executable(test_sonymedia test_sonymedia.cpp
        ../src/core/sonymedia.h ../src/core/sonymedia.cpp
        ../src/core/sonymediasession.h ../src/core/sonymediasession.cpp)
    target_include_directories(test_sonymedia PRIVATE ../src "${_sony_headers}")
    target_link_libraries(test_sonymedia PRIVATE fake_sony_sdk Qt6::Gui Qt6::Test)
    set_target_properties(test_sonymedia PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sonymedia")
    add_custom_command(TARGET test_sonymedia POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:fake_sony_sdk>" "$<TARGET_FILE_DIR:test_sonymedia>"
        VERBATIM)
    astrosony_deploy_qt(test_sonymedia)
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
