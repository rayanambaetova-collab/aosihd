cmake_minimum_required(VERSION 3.21)
project(GDModMenu VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)

add_library(${PROJECT_NAME} SHARED ${SOURCES})

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find GEODE_SDK environment variable")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

if (NOT DEFINED FFMPEG_ROOT)
    set(FFMPEG_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffmpeg")
endif()

if (EXISTS "${FFMPEG_ROOT}/include")
    target_include_directories(${PROJECT_NAME} PRIVATE "${FFMPEG_ROOT}/include")
endif()

if (EXISTS "${FFMPEG_ROOT}/lib")
    target_link_directories(${PROJECT_NAME} PRIVATE "${FFMPEG_ROOT}/lib")
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
    avformat
    avcodec
    avutil
    swscale
    swresample
)

if (WIN32 AND EXISTS "${FFMPEG_ROOT}/bin")
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
            "${FFMPEG_ROOT}/bin"
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
    )
endif()

setup_geode_mod(${PROJECT_NAME})
