cmake_minimum_required(VERSION 3.25)
project(opi_terminal VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets Network SerialPort)

add_library(terminal_serial STATIC src/serial.cpp)
target_link_libraries(terminal_serial PUBLIC Qt6::Widgets Qt6::SerialPort)
target_include_directories(terminal_serial PUBLIC src)

add_executable(opi-terminal src/main.cpp src/display.cpp src/system.cpp)
target_link_libraries(opi-terminal PRIVATE terminal_serial Qt6::Widgets Qt6::Network)
target_compile_definitions(opi-terminal PRIVATE OPI_TERMINAL_VERSION="${PROJECT_VERSION}")
target_compile_options(opi-terminal PRIVATE -Wall -Wextra -Wpedantic)
target_compile_options(terminal_serial PRIVATE -Wall -Wextra -Wpedantic)
install(TARGETS opi-terminal RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
    add_executable(serial-test tests/serial-test.cpp)
    target_link_libraries(serial-test PRIVATE terminal_serial)
    add_test(NAME serial-parser COMMAND serial-test)
    add_test(NAME gui-offscreen COMMAND opi-terminal --smoke-test)
    set_tests_properties(gui-offscreen PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        TIMEOUT 10)
endif()
