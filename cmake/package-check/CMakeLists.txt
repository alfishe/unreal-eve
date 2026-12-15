# unreal-eve - a host that uses the installed package (the eve_package test): finds it,
# links eve::emu from a plain C program and runs.
cmake_minimum_required(VERSION 3.16)
project(eve_package_check LANGUAGES C CXX)

find_package(eve 0.1 REQUIRED)

add_executable(package_check main.c)
target_link_libraries(package_check PRIVATE eve::emu)
# The library is C++: link with the C++ driver so its runtime comes along.
set_target_properties(package_check PROPERTIES LINKER_LANGUAGE CXX)

enable_testing()
add_test(NAME package_check COMMAND package_check)
