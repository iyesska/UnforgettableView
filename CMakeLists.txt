cmake_minimum_required(VERSION 3.25)

project(UnforgettableView
    VERSION 0.1.21
    DESCRIPTION "Native Windows media viewer for images, video, GIF and audio"
    HOMEPAGE_URL "https://github.com/iyesska/UnforgettableView"
    LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "UnforgettableView targets Windows only.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

enable_testing()

# ---------------------------------------------------------------------------
# Resources
# ---------------------------------------------------------------------------

set(UF_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${UF_GENERATED_DIR}")

set(UF_RESOURCE_FILE "${UF_GENERATED_DIR}/resources.rc")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/src/app/resources.rc.in" "${UF_RESOURCE_FILE}" @ONLY)

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------

set(UF_SOURCES
    src/app/main.cpp
    src/app/main_window.cpp
    src/app/menu_window.cpp
    src/app/input_dialog.cpp
    src/app/help_dialog.cpp

    src/core/filesystem/folder_scan.cpp
    src/core/filesystem/folder_scanner.cpp
    src/core/filesystem/media_types.cpp

    src/core/storage/settings.cpp

    src/core/text/format.cpp
    src/core/text/localization.cpp
    src/core/text/utf8.cpp

    src/media/image.cpp
    src/media/image_loader.cpp
    src/media/metadata.cpp
    src/media/metadata_loader.cpp
    src/media/player.cpp
    src/media/probe.cpp
    src/media/thumbnail.cpp
    src/media/waveform.cpp

    src/platform/windows/system_theme.cpp
    src/platform/windows/shell_integration.cpp
    src/platform/windows/association_defaults.cpp
    src/platform/windows/win32_error.cpp

    src/ui/components/tab_strip.cpp
    src/ui/components/title_bar.cpp
    src/ui/components/toolbar.cpp
    src/ui/components/transport_bar.cpp

    src/ui/accessibility/uia_provider.cpp

    src/ui/rendering/icons.cpp
    src/ui/rendering/renderer.cpp

    src/ui/theme/theme.cpp

    "${UF_RESOURCE_FILE}"
)

add_executable(UnforgettableView WIN32 ${UF_SOURCES})

target_include_directories(UnforgettableView PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv/include"
    "${UF_GENERATED_DIR}"
)

target_compile_definitions(UnforgettableView PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
    UF_VERSION=L\"${PROJECT_VERSION}\"
)

target_compile_options(UnforgettableView PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /EHsc /utf-8 /Zc:__cplusplus /Zc:preprocessor /MP>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra>
)

target_link_libraries(UnforgettableView PRIVATE
    d2d1
    dwrite
    dwmapi
    comctl32
    comdlg32
    ole32
    propsys
    shell32
    shlwapi
    user32
    gdi32
    advapi32
    bcrypt
    windowscodecs
    uxtheme
    shcore
    uiautomationcore
)

if(MSVC)
    target_link_options(UnforgettableView PRIVATE /MANIFEST:NO)
    set_property(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT UnforgettableView)
endif()

# The playback engine is loaded at runtime; ship the DLL next to the executable
# when it has been fetched into the working tree.
set(UF_MPV_DLL "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv/libmpv-2.dll")
if(EXISTS "${UF_MPV_DLL}")
    add_custom_command(TARGET UnforgettableView POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${UF_MPV_DLL}" "$<TARGET_FILE_DIR:UnforgettableView>/libmpv-2.dll"
        COMMENT "Copying libmpv-2.dll next to UnforgettableView.exe"
        VERBATIM)
else()
    message(STATUS "libmpv-2.dll not found in third_party/mpv; fetch it with scripts/fetch-deps.ps1")
endif()

# FFmpeg provides probing, grid thumbnails, timeline previews and audio
# waveforms. libmpv remains the only playback engine.
set(UF_FFMPEG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffmpeg")
if(EXISTS "${UF_FFMPEG_DIR}/include/libavformat/avformat.h" AND
   EXISTS "${UF_FFMPEG_DIR}/lib/avformat.lib")
    target_compile_definitions(UnforgettableView PRIVATE UF_HAVE_FFMPEG=1)
    if(MSVC)
        target_compile_options(UnforgettableView PRIVATE
            "/external:W0"
            "/external:I${UF_FFMPEG_DIR}/include")
    else()
        target_include_directories(UnforgettableView PRIVATE "${UF_FFMPEG_DIR}/include")
    endif()
    target_link_directories(UnforgettableView PRIVATE "${UF_FFMPEG_DIR}/lib")
    target_link_libraries(UnforgettableView PRIVATE
        avformat
        avcodec
        avutil
        swscale
        swresample
    )

    file(GLOB UF_FFMPEG_DLLS "${UF_FFMPEG_DIR}/bin/*.dll")
    list(FILTER UF_FFMPEG_DLLS INCLUDE REGEX "(avcodec|avformat|avutil|swscale|swresample)-")
    foreach(UF_FFMPEG_DLL IN LISTS UF_FFMPEG_DLLS)
        get_filename_component(UF_FFMPEG_DLL_NAME "${UF_FFMPEG_DLL}" NAME)
        add_custom_command(TARGET UnforgettableView POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${UF_FFMPEG_DLL}"
                    "$<TARGET_FILE_DIR:UnforgettableView>/${UF_FFMPEG_DLL_NAME}"
            COMMENT "Copying ${UF_FFMPEG_DLL_NAME} next to UnforgettableView.exe"
            VERBATIM)
    endforeach()
else()
    message(STATUS "FFmpeg dev libraries not found in third_party/ffmpeg; probe, thumbnails and waveforms are disabled")
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

add_subdirectory(tests)
