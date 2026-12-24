cmake_minimum_required(VERSION 3.21)

project(osciviz
    VERSION 1.0.0
    LANGUAGES C
)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(SDL3 CONFIG REQUIRED)
find_package(SndFile REQUIRED)

add_executable(osciviz
    src/osciviz.c
)

target_include_directories(osciviz PRIVATE
    include
)

target_link_libraries(osciviz PRIVATE 
    SDL3::SDL3
    SndFile::sndfile
)

if(MSVC)
    target_compile_options(osciviz PRIVATE
        /W4
    )
else()
    target_compile_options(osciviz PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()
