cmake_minimum_required(VERSION 3.28)

project(CLI-chat-server)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

add_executable(server server.cpp IPfuncs.cpp)
add_executable(client client.cpp)

target_link_libraries(server Threads::Threads)
target_link_libraries(client Threads::Threads)