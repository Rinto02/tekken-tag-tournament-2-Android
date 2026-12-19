cmake_minimum_required(VERSION 3.20)
project(ttt2_android CXX)

# Android / POSIX build of the Tekken Tag Tournament 2 port.
#
# Milestone 1: the platform layer (src/platform) that replaces the Win32 calls the runtime
# makes. It builds for the NDK (arm64-v8a) and for a Linux host, where its tests run.
# The runtime itself (src/runtime) is moved onto this layer step by step; see port/ANDROID.md.
#
#   Host:    cmake -S port/android -B build-host && cmake --build build-host && ctest --test-dir build-host
#   Android: cmake -S port/android -B build-android \
#              -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake \
#              -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(PLATFORM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src/platform")

add_library(ttt2_platform STATIC
    "${PLATFORM_DIR}/posix_memory.cpp"
    "${PLATFORM_DIR}/posix_fault.cpp"
    "${PLATFORM_DIR}/posix_clock_event.cpp"
    "${PLATFORM_DIR}/runtime_core.cpp"
    "${PLATFORM_DIR}/audio_vulkan.cpp"
    "${PLATFORM_DIR}/vulkan_shell.cpp")
# Portable runtime files that need no PPC/generated headers yet (milestone 2 start).
add_library(ttt2_runtime_portable STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime/guest_time.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime/runtime_math.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime/kernel/guest_heap.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime/kernel/menu_doc.cpp")
target_include_directories(ttt2_runtime_portable PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/runtime/kernel")
target_link_libraries(ttt2_platform PUBLIC ttt2_runtime_portable)
target_include_directories(ttt2_platform PUBLIC "${PLATFORM_DIR}")
target_compile_options(ttt2_platform PRIVATE -Wall -Wextra)

find_package(Threads REQUIRED)
target_link_libraries(ttt2_platform PUBLIC Threads::Threads)
if(ANDROID)
    target_link_libraries(ttt2_platform PUBLIC aaudio log vulkan android)
endif()

if(ANDROID)
    add_library(ttt2 SHARED "${CMAKE_CURRENT_SOURCE_DIR}/native/ttt2_jni.cpp")
    target_link_libraries(ttt2 PRIVATE ttt2_platform vulkan android log aaudio)
    target_compile_options(ttt2 PRIVATE -O3 -Wall -Wextra)
endif()

add_executable(platform_test "${PLATFORM_DIR}/platform_test.cpp")
target_link_libraries(platform_test PRIVATE ttt2_platform)

if(NOT ANDROID)
    enable_testing()
    add_test(NAME platform COMMAND platform_test)
endif()
