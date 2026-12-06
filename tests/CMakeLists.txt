cmake_minimum_required(VERSION 3.20)
project(grip_control_tests C)

add_executable(test_grip_control test_grip_control.c ../src/grip_control.c)
target_include_directories(test_grip_control PRIVATE ../include)
target_compile_features(test_grip_control PRIVATE c_std_11)
target_compile_options(test_grip_control PRIVATE -Wall -Wextra -Werror)
target_link_libraries(test_grip_control PRIVATE m)

enable_testing()
add_test(NAME grip_control COMMAND test_grip_control)
