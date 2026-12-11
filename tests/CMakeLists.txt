add_executable(test_simulatedcamera test_simulatedcamera.cpp)
target_link_libraries(test_simulatedcamera PRIVATE astrosony_core Qt6::Test)
if(WIN32)
    # Each deployment needs its own directory when targets build in parallel.
    set_target_properties(test_simulatedcamera PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/simulatedcamera")
    astrosony_deploy_qt(test_simulatedcamera)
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
endif()
add_test(NAME mainwindow COMMAND test_mainwindow)
