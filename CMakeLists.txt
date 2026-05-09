cmake_minimum_required(VERSION 3.20)
project(SpriteMotion CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_executable(spritemotion
        main.cpp
        src/png_io.cpp
        src/frame_sequence.cpp
        src/native_gui.cpp
        src/video_encoder.cpp
        src/frame_detector.cpp
        src/anim_classifier.cpp
        src/manifest.cpp
        src/trim.cpp
)

target_include_directories(spritemotion PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

if(WIN32)
    target_link_libraries(spritemotion PRIVATE ole32 uuid shell32 gdi32)
endif()
