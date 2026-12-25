# Harvest Moon: A Wonderful Life - Special Edition (NTSC-U)

cmake_minimum_required(VERSION 3.25)
project(HMAWL LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(sdk/cmake/Ps2Recomp.cmake)

file(GLOB PS2_HOST_SOURCES CONFIGURE_DEPENDS src/*/*.cpp)
list(FILTER PS2_HOST_SOURCES EXCLUDE REGEX "/src/game/")

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/game.toml)
file(STRINGS config/game.toml GAME_PARTITIONS REGEX "^partitions *=")
string(REGEX MATCH "[0-9]+" GAME_PARTITIONS "${GAME_PARTITIONS}")
if(NOT GAME_PARTITIONS)
    set(GAME_PARTITIONS 64)
endif()

if(NOT ANDROID)
    add_executable(disc_extract EXCLUDE_FROM_ALL tools/disc_extract.cpp sdk/runtime/elf/iso9660.cpp sdk/runtime/core/log.cpp)
    target_include_directories(disc_extract PRIVATE sdk/runtime)
    target_link_libraries(disc_extract PRIVATE chdr-static)
    if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/assets/SLUS_211.71)
        message(STATUS "No assets/SLUS_211.71 yet: only disc_extract can be built")
        return() # build.bat takes the ELF out of the disc image, then configures again
    endif()
endif()

# target = GAME_EXE in build.bat, elf = GAME_ELF in assets/
add_elf_image(HMAWL SLUS_211.71 game.toml ${GAME_PARTITIONS} game)

if(ANDROID)
    return() # that was all of libmain.so; its movies are decoded by libmpeg2
endif()

# src/game/movie.cpp plays the Sofdec movies with FFmpeg
set_source_files_properties(src/game/movie.cpp PROPERTIES INCLUDE_DIRECTORIES "${ffmpeg_SOURCE_DIR}/include")
foreach(lib avformat avcodec avutil swscale)
    target_link_libraries(HMAWL PRIVATE "${ffmpeg_SOURCE_DIR}/lib/${lib}.lib")
endforeach()
file(GLOB AVFORMAT_DLL "${ffmpeg_SOURCE_DIR}/bin/avformat-*.dll")
add_custom_command(TARGET HMAWL POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${AVFORMAT_DLL} $<TARGET_FILE_DIR:HMAWL>)
