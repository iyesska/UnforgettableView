add_executable(uf_core_tests
    test_core.cpp

    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/filesystem/media_types.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/storage/settings.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/text/format.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/text/localization.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/text/utf8.cpp"
)

target_include_directories(uf_core_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../src"
)

target_compile_definitions(uf_core_tests PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
)

target_compile_options(uf_core_tests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /EHsc /utf-8 /Zc:__cplusplus>
)

target_link_libraries(uf_core_tests PRIVATE
    ole32
    shell32
    shlwapi
    user32
)

add_test(NAME core COMMAND uf_core_tests)

add_executable(uf_association_tests
    test_associations.cpp

    "${CMAKE_CURRENT_SOURCE_DIR}/../src/platform/windows/shell_integration.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/text/localization.cpp"
)

target_include_directories(uf_association_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../src"
)

target_compile_definitions(uf_association_tests PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
)

target_compile_options(uf_association_tests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /EHsc /utf-8 /Zc:__cplusplus>
)

target_link_libraries(uf_association_tests PRIVATE
    advapi32
    shell32
)

add_test(NAME associations COMMAND uf_association_tests)
