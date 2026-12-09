cmake_minimum_required(VERSION 3.16)

set(CMAKE_CXX_COMPILER "/usr/bin/clang++" CACHE STRING "C++ compiler")

project(skyway-bgm-bot C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ---- RNNoise (VAD) ----
# 学習済みの重み(rnn_data.c)がソースに同梱されているv0.1.1を利用する。
include(FetchContent)
FetchContent_Declare(rnnoise
    GIT_REPOSITORY https://github.com/xiph/rnnoise.git
    GIT_TAG v0.1.1
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(rnnoise)

add_library(rnnoise STATIC
    ${rnnoise_SOURCE_DIR}/src/celt_lpc.c
    ${rnnoise_SOURCE_DIR}/src/denoise.c
    ${rnnoise_SOURCE_DIR}/src/kiss_fft.c
    ${rnnoise_SOURCE_DIR}/src/pitch.c
    ${rnnoise_SOURCE_DIR}/src/rnn.c
    ${rnnoise_SOURCE_DIR}/src/rnn_data.c
    ${rnnoise_SOURCE_DIR}/src/rnn_reader.c)
target_include_directories(rnnoise PUBLIC ${rnnoise_SOURCE_DIR}/include)
target_link_libraries(rnnoise PUBLIC m)

# ---- SkyWayに依存しない音声処理 (BGMの読み込み / VAD / ダッキング) ----
add_library(bgm-audio STATIC
    src/bgm_source.cpp
    src/ducker.cpp
    src/voice_detector.cpp)
target_include_directories(bgm-audio PUBLIC src)
target_link_libraries(bgm-audio PUBLIC rnnoise)

# 音声ファイル同士でダッキングの挙動を確認するためのオフラインツール
add_executable(ducking_sim tools/ducking_sim.cpp)
target_link_libraries(ducking_sim PRIVATE bgm-audio)

# ---- SkyWay Linux SDK ----
# SDKはリポジトリに含めていない。配布されているzipをこのディレクトリで展開し、include/ と libs/ を配置する。
set(SKYWAY_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)
set(SKYWAY_LIB ${CMAKE_CURRENT_SOURCE_DIR}/libs/libskyway-linux.a)
if(NOT EXISTS ${SKYWAY_LIB} OR NOT EXISTS ${SKYWAY_INCLUDE_DIR}/skyway)
    message(FATAL_ERROR
        "SkyWay Linux SDK not found. Place the SDK in include/ and libs/ (see README.md).")
endif()

add_executable(bgm_bot
    src/main.cpp
    src/bgm_bot.cpp)
target_compile_definitions(bgm_bot PRIVATE WEBRTC_LINUX=1 WEBRTC_POSIX=1)
target_compile_options(bgm_bot PRIVATE -Wno-deprecated-declarations)
target_include_directories(bgm_bot SYSTEM PRIVATE
    ${SKYWAY_INCLUDE_DIR}
    ${SKYWAY_INCLUDE_DIR}/external/libmediasoupclient/include
    ${SKYWAY_INCLUDE_DIR}/external/libsdptransform
    ${SKYWAY_INCLUDE_DIR}/external/libwebrtc
    ${SKYWAY_INCLUDE_DIR}/external/libwebrtc/third_party/abseil-cpp
    ${SKYWAY_INCLUDE_DIR}/external/libwebrtc/third_party/boringssl/src/include
    ${SKYWAY_INCLUDE_DIR}/external/boost)
target_link_libraries(bgm_bot PRIVATE
    bgm-audio
    ${SKYWAY_LIB}
    pthread
    atomic
    avcodec
    X11
    glib-2.0
    gio-2.0
    gobject-2.0
    dl)
