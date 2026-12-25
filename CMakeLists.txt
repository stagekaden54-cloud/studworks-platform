cmake_minimum_required(VERSION 3.16)
project(Studworks LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(STUDWORKS_IOS TRUE)
endif()

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

if(APPLE)
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew" "/usr/local")
    enable_language(OBJCXX)
endif()

include(FetchContent)

if(STUDWORKS_IOS)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(sdl2
        URL https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz
        URL_HASH SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
    )
    FetchContent_MakeAvailable(sdl2)
else()
    find_package(SDL2 REQUIRED)
endif()

set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(DISABLE_PACKAGE_CONFIG_AND_INSTALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(mbedtls
    URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2
    URL_HASH SHA256=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
    DOWNLOAD_EXTRACT_TIMESTAMP ON
)
FetchContent_MakeAvailable(mbedtls)

set(WEBP_BUILD_ANIM_UTILS OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_CWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_DWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_GIF2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_IMG2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_VWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPINFO OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPMUX OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(libwebp
    URL https://github.com/webmproject/libwebp/archive/refs/tags/v1.6.0.tar.gz
    URL_HASH SHA256=93a852c2b3efafee3723efd4636de855b46f9fe1efddd607e1f42f60fc8f2136
    DOWNLOAD_EXTRACT_TIMESTAMP ON
)
FetchContent_MakeAvailable(libwebp)

set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_WEB OFF CACHE BOOL "" FORCE)
set(LUAU_WERROR OFF CACHE BOOL "" FORCE)
FetchContent_Declare(luau
    URL https://github.com/luau-lang/luau/archive/refs/tags/0.751.tar.gz
    URL_HASH SHA256=d3646b335c301c2a178ebf4569d4e850941a98ae0a48c53e23d60ce002302112
    DOWNLOAD_EXTRACT_TIMESTAMP ON
)
FetchContent_MakeAvailable(luau)

set(STUDWORKS_ENGINE_SOURCES
    src/core/core.cpp
    src/utilities/json.cpp
    src/physics/physics.cpp
    src/player/player.cpp
    src/protocol/protocol.cpp
    src/resources/assets.cpp
    src/resources/mesh.cpp
    src/audio/audio.cpp
    src/networking/http.cpp
    src/networking/http_wininet.cpp
    src/networking/tls.cpp
    src/networking/game_net.cpp
    src/scripting/scripting.cpp
    src/rendering/gl.cpp
    src/rendering/hud.cpp
    src/rendering/renderer.cpp
    src/platform/sdl_platform.cpp
    src/input/input.cpp
    src/application/app.cpp
)

if(APPLE)
    list(APPEND STUDWORKS_ENGINE_SOURCES
        src/networking/http_apple.mm
        src/platform/ios_support.mm
        src/audio/audio_apple.mm
    )
endif()

add_library(studworks_engine STATIC ${STUDWORKS_ENGINE_SOURCES})
target_include_directories(studworks_engine PUBLIC include)
target_link_libraries(studworks_engine PUBLIC mbedtls mbedx509 mbedcrypto Luau.VM Luau.Compiler)
if(TARGET webp)
    target_link_libraries(studworks_engine PUBLIC webp)
elseif(TARGET WebP::webp)
    target_link_libraries(studworks_engine PUBLIC WebP::webp)
else()
    message(FATAL_ERROR "libwebp target was not produced")
endif()
if(STUDWORKS_IOS)
    target_compile_definitions(studworks_engine PUBLIC STUDWORKS_GLES=1)
    target_include_directories(studworks_engine PUBLIC ${sdl2_SOURCE_DIR}/include)
    target_link_libraries(studworks_engine PUBLIC SDL2::SDL2-static)
    set_source_files_properties(src/networking/http_apple.mm src/platform/ios_support.mm src/audio/audio_apple.mm PROPERTIES
        COMPILE_FLAGS "-fobjc-arc")
elseif(TARGET SDL2::SDL2)
    target_link_libraries(studworks_engine PUBLIC SDL2::SDL2)
else()
    target_include_directories(studworks_engine PUBLIC ${SDL2_INCLUDE_DIRS})
    target_link_libraries(studworks_engine PUBLIC ${SDL2_LIBRARIES})
endif()
if(NOT STUDWORKS_IOS AND NOT TARGET SDL2::SDL2)
    target_include_directories(studworks_engine PRIVATE ${SDL2_INCLUDE_DIRS})
endif()

if(WIN32)
    target_link_libraries(studworks_engine PUBLIC opengl32 winhttp wininet ws2_32)
    target_compile_definitions(studworks_engine PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
elseif(STUDWORKS_IOS)
    target_link_libraries(studworks_engine PUBLIC
        "-framework OpenGLES"
        "-framework UIKit"
        "-framework Foundation"
        "-framework QuartzCore"
        "-framework CoreGraphics"
        "-framework CoreAudio"
        "-framework AudioToolbox"
        "-framework AVFoundation"
        "-framework GameController"
        "-framework CoreMotion"
        "-framework Metal"
    )
elseif(APPLE)
    target_link_libraries(studworks_engine PUBLIC "-framework OpenGL" "-framework Cocoa" "-framework Foundation"
                          "-framework AudioToolbox" "-framework CoreAudio")
    set_source_files_properties(src/networking/http_apple.mm src/platform/ios_support.mm src/audio/audio_apple.mm PROPERTIES
        COMPILE_FLAGS "-fobjc-arc")
else()
    target_link_libraries(studworks_engine PUBLIC GL dl pthread)
endif()

if(STUDWORKS_IOS)
    add_executable(Studworks src/application/main.cpp ios/scene.mm)
    set_source_files_properties(ios/scene.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
else()
    add_executable(Studworks src/application/main.cpp)
endif()
target_link_libraries(Studworks PRIVATE studworks_engine)
set_target_properties(Studworks PROPERTIES OUTPUT_NAME Studworks)

if(STUDWORKS_IOS)
    if(TARGET SDL2::SDL2main)
        target_link_libraries(Studworks PRIVATE SDL2::SDL2main)
    endif()
    set_target_properties(Studworks PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_GUI_IDENTIFIER com.studworks.Player
        MACOSX_BUNDLE_BUNDLE_NAME Studworks
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/ios/Info.plist
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER com.studworks.Player
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
        XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "15.0"
        XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
        XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
    )
endif()

if(NOT STUDWORKS_IOS)
    add_executable(StudworksServer src/application/server_main.cpp)
    target_link_libraries(StudworksServer PRIVATE studworks_engine)
    set_target_properties(StudworksServer PROPERTIES OUTPUT_NAME StudworksServer)

    add_executable(studworks_tests tests/tests.cpp)
    target_link_libraries(studworks_tests PRIVATE studworks_engine)
endif()

if(WIN32)
    if(MSVC)
        target_link_options(Studworks PRIVATE /SUBSYSTEM:CONSOLE)
        target_link_options(StudworksServer PRIVATE /SUBSYSTEM:CONSOLE)
        target_link_options(studworks_tests PRIVATE /SUBSYSTEM:CONSOLE)
    else()
        target_link_options(Studworks PRIVATE -mconsole)
        target_link_options(StudworksServer PRIVATE -mconsole)
        target_link_options(studworks_tests PRIVATE -mconsole)
    endif()
endif()

add_custom_command(TARGET Studworks POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/content
            $<TARGET_FILE_DIR:Studworks>/content)

if(WIN32)
    if(TARGET SDL2::SDL2)
        add_custom_command(TARGET Studworks POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_FILE:SDL2::SDL2>
                    $<TARGET_FILE_DIR:Studworks>)
    elseif(EXISTS "${CMAKE_PREFIX_PATH}/bin/SDL2.dll")
        add_custom_command(TARGET Studworks POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_PREFIX_PATH}/bin/SDL2.dll"
                    $<TARGET_FILE_DIR:Studworks>)
    endif()
endif()

if(NOT STUDWORKS_IOS)
    enable_testing()
    add_test(NAME studworks_tests COMMAND studworks_tests)
    add_test(NAME studworks_headless COMMAND Studworks --headless)
endif()
