cmake_minimum_required(VERSION 3.16)
project(Studworks LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

if(APPLE)
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew" "/usr/local")
endif()

find_package(SDL2 REQUIRED)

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
    src/networking/game_net.cpp
    src/rendering/gl.cpp
    src/rendering/hud.cpp
    src/rendering/renderer.cpp
    src/platform/sdl_platform.cpp
    src/input/input.cpp
    src/application/app.cpp
)

add_library(studworks_engine STATIC ${STUDWORKS_ENGINE_SOURCES})
target_include_directories(studworks_engine PUBLIC include)
target_include_directories(studworks_engine PRIVATE ${SDL2_INCLUDE_DIRS})
if(TARGET SDL2::SDL2)
    target_link_libraries(studworks_engine PUBLIC SDL2::SDL2)
else()
    target_include_directories(studworks_engine PUBLIC ${SDL2_INCLUDE_DIRS})
    target_link_libraries(studworks_engine PUBLIC ${SDL2_LIBRARIES})
endif()

if(WIN32)
    target_link_libraries(studworks_engine PUBLIC opengl32 winhttp wininet ws2_32)
    target_compile_definitions(studworks_engine PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
elseif(APPLE)
    target_link_libraries(studworks_engine PUBLIC "-framework OpenGL" "-framework Cocoa")
else()
    target_link_libraries(studworks_engine PUBLIC GL dl pthread)
endif()

add_executable(Studworks src/application/main.cpp)
target_link_libraries(Studworks PRIVATE studworks_engine)
set_target_properties(Studworks PROPERTIES OUTPUT_NAME Studworks)

add_executable(StudworksServer src/application/server_main.cpp)
target_link_libraries(StudworksServer PRIVATE studworks_engine)
set_target_properties(StudworksServer PROPERTIES OUTPUT_NAME StudworksServer)

add_executable(studworks_tests tests/tests.cpp)
target_link_libraries(studworks_tests PRIVATE studworks_engine)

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

enable_testing()
add_test(NAME studworks_tests COMMAND studworks_tests)
add_test(NAME studworks_headless COMMAND Studworks --headless)
