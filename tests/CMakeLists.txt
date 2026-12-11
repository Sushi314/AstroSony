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

add_executable(test_mainwindow
    test_mainwindow.cpp
    ../src/app/mainwindow.cpp
    ../src/app/mainwindow.h)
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
    add_library(fake_sony_sdk SHARED fake_sony_sdk.cpp)
    target_include_directories(fake_sony_sdk PRIVATE "${_sony_headers}")
    target_compile_definitions(fake_sony_sdk PRIVATE CR_SDK_EXPORTS UNICODE _UNICODE)
    set_target_properties(fake_sony_sdk PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sony")

    add_executable(test_sonycamera
        test_sonycamera.cpp
        ../src/core/camerabackend.h
        ../src/core/sonycamera.h
        ../src/core/sonycamera.cpp)
    target_include_directories(test_sonycamera PRIVATE ../src "${_sony_headers}")
    target_link_libraries(test_sonycamera PRIVATE fake_sony_sdk Qt6::Core Qt6::Test)
    set_target_properties(test_sonycamera PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sony")
    astrosony_deploy_qt(test_sonycamera)
    add_test(NAME sonycamera_fake COMMAND test_sonycamera)
endif()
