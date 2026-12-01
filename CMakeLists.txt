cmake_minimum_required(VERSION 3.21)
project(GDModMenu VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)

add_library(${PROJECT_NAME} SHARED ${SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE src)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find GEODE_SDK environment variable")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})

# Опциональное подключение FFmpeg для рендера (не роняет сборку, если бинарников нет на раннере)
find_path(FFMPEG_INCLUDE_DIR NAMES libavformat/avformat.h)
find_library(AVFORMAT_LIB NAMES avformat)
find_library(AVCODEC_LIB NAMES avcodec)
find_library(AVUTIL_LIB NAMES avutil)
find_library(SWSCALE_LIB NAMES swscale)
find_library(SWRESAMPLE_LIB NAMES swresample)

if (FFMPEG_INCLUDE_DIR AND AVFORMAT_LIB AND AVCODEC_LIB AND AVUTIL_LIB AND SWSCALE_LIB AND SWRESAMPLE_LIB)
    message(STATUS "FFmpeg found — enabling MP4 encoding")
    target_compile_definitions(${PROJECT_NAME} PRIVATE HAS_FFMPEG=1)
    target_include_directories(${PROJECT_NAME} PRIVATE ${FFMPEG_INCLUDE_DIR})
    # Используем plain-синтаксис без PRIVATE/PUBLIC, чтобы совпасть с setup_geode_mod
    target_link_libraries(${PROJECT_NAME}
        ${AVFORMAT_LIB}
        ${AVCODEC_LIB}
        ${AVUTIL_LIB}
        ${SWSCALE_LIB}
        ${SWRESAMPLE_LIB}
    )
else()
    message(WARNING "FFmpeg libraries not found — building render module in fallback mode")
endif()
