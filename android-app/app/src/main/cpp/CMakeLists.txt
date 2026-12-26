cmake_minimum_required(VERSION 3.22.1)
project(velqi_android_native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Enforce 16 KB ELF LOAD segment alignment for Android 15 / 16 (API 35 / 36)
add_link_options(-Wl,-z,max-page-size=16384 -Wl,-z,noexecstack)

find_library(ANDROID_LIB android REQUIRED)
find_library(LOG_LIB log REQUIRED)

add_library(velqi_display SHARED velqi_display.cpp)
target_link_libraries(velqi_display ${ANDROID_LIB} ${LOG_LIB})

add_library(velqi_audio SHARED velqi_audio.cpp)
target_link_libraries(velqi_audio ${LOG_LIB})
