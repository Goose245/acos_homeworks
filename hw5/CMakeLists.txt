cmake_minimum_required(VERSION 3.16)
project(idz5 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

add_compile_definitions(_POSIX_C_SOURCE=200809L)
add_compile_options(-Wall -Wextra -Wpedantic)

add_library(net STATIC src/net.c src/net.h)

add_executable(server src/server.c)
add_executable(barber src/barber.c)
add_executable(observer src/observer.c)

target_link_libraries(server PRIVATE net)
target_link_libraries(barber PRIVATE net)
target_link_libraries(observer PRIVATE net)