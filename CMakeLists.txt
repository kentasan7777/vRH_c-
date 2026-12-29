cmake_minimum_required(VERSION 3.22)
project(reyhueco C CXX)

include(FetchContent)
set(PLATFORM "Android" CACHE STRING "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(raylib)

add_library(main SHARED main.cpp)
target_link_libraries(main raylib)
# Sin esto Android no encuentra el punto de entrada y la app se cierra al abrir
target_link_options(main PRIVATE -u ANativeActivity_onCreate)
