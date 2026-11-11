cmake_minimum_required(VERSION 3.16)
project(comms_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

enable_testing()

add_executable(test_comms
    test_comms.c
    ../Core/Src/comms.c
)

target_include_directories(test_comms PRIVATE
    mocks
    ../Core/Inc
)

add_test(NAME comms_unit_tests COMMAND test_comms)
