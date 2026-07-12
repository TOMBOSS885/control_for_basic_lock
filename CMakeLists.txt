cmake_minimum_required(VERSION 3.20)
project(SmartBluetoothConsole LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

find_package(EuiNeo REQUIRED CONFIG
    PATHS "${CMAKE_CURRENT_SOURCE_DIR}/lib/cmake/EuiNeo"
    NO_DEFAULT_PATH)

add_executable(smart_bluetooth WIN32
    src/app.rc
    src/main.cpp
    src/protocol.cpp
    src/serial_port.cpp)
target_include_directories(smart_bluetooth PRIVATE src)
target_link_libraries(smart_bluetooth PRIVATE eui::neo setupapi)
target_compile_definitions(smart_bluetooth PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(smart_bluetooth PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_executable(protocol_tests
    tests/protocol_tests.cpp
    src/protocol.cpp)
target_include_directories(protocol_tests PRIVATE src)
target_compile_options(protocol_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

enable_testing()
add_test(NAME protocol_tests COMMAND protocol_tests)

add_custom_command(TARGET smart_bluetooth POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:smart_bluetooth>/assets")
