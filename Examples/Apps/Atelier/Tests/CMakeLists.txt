# Host tests of Atelier and Atelier Picker: the real service and the real LVGL screens on a fake kernel
# with a virtual clock. They need UNA_SDK, a C++17 compiler and CMake; no SDL2, no download.
#   cmake -S . -B <build dir> && cmake --build <build dir> -j && ctest --test-dir <build dir> --output-on-failure
cmake_minimum_required(VERSION 3.21)

if("$ENV{UNA_SDK}" STREQUAL "")
    message(FATAL_ERROR "UNA_SDK environment variable is not set. Point it at the SDK root.")
endif()

project(AtelierTests C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()
enable_testing()

include($ENV{UNA_SDK}/cmake/una-sdk.cmake)
set(ATELIER ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(PICKER ${CMAKE_CURRENT_SOURCE_DIR}/../../AtelierPicker)

add_library(fake_kernel STATIC
    $ENV{UNA_SDK}/Tests/Host/support/KernelTestDoubles.cpp
    $ENV{UNA_SDK}/Libs/Source/UnaLogger/Logger.cpp
    ${UNA_SDK_SOURCES_JSON}
)
target_include_directories(fake_kernel PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${ATELIER}/Software/Libs/Header
    $ENV{UNA_SDK}/Tests/Host/support
    $ENV{UNA_SDK}/Libs/Header
    ${UNA_SDK_INCLUDE_DIRS_JSON}
)

add_executable(service_test
    service_test.cpp
    ${ATELIER}/Software/Libs/Sources/Service.cpp
    $ENV{UNA_SDK}/Libs/Source/SensorLayer/SensorConnection.cpp
)
target_compile_options(service_test PRIVATE -Wall -Wextra -fsanitize=address,undefined)
target_link_options(service_test PRIVATE -fsanitize=address,undefined)
target_link_libraries(service_test PRIVATE fake_kernel)
add_test(NAME service_test COMMAND service_test)

add_library(lvgl_port STATIC
    $ENV{UNA_SDK}/Libs/Source/Port/LVGL/LvglPort.cpp
    $ENV{UNA_SDK}/Libs/Source/Port/GuiCommandProcessor.cpp
    ${UNA_SDK_SOURCES_GUI_LVGL_WIDGETS}
    ${UNA_SDK_LVGL_SOURCES}
)
target_include_directories(lvgl_port PUBLIC ${UNA_SDK_INCLUDE_DIRS_GUI_LVGL})
target_compile_definitions(lvgl_port PUBLIC ${UNA_SDK_DEFINES_GUI_LVGL})
target_link_libraries(lvgl_port PUBLIC fake_kernel)

function(add_gui_test name app source)
    include(${app}/Software/Apps/LVGL-GUI/lvgl-gui.cmake)
    add_executable(${name} ${source} ${GUI_APP_SOURCES})
    target_include_directories(${name} PRIVATE ${GUI_APP_INCLUDE_DIRS})
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    target_link_libraries(${name} PRIVATE lvgl_port)
    add_test(NAME ${name} COMMAND ${name})
endfunction()
add_gui_test(face_test ${ATELIER} face_test.cpp)
add_gui_test(picker_test ${PICKER} ${PICKER}/Tests/picker_test.cpp)
