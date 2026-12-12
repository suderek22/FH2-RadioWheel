cmake_minimum_required(VERSION 3.21)
project(FH2RadioWheel VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(CTest)

add_library(radio_wheel_selection STATIC src/selection.cpp)
target_compile_features(radio_wheel_selection PUBLIC cxx_std_20)
target_include_directories(radio_wheel_selection PUBLIC src)

if(BUILD_TESTING)
    add_executable(radio_wheel_selection_test tests/selection.cpp)
    target_link_libraries(radio_wheel_selection_test PRIVATE radio_wheel_selection)
    add_test(NAME radio_wheel_selection COMMAND radio_wheel_selection_test)
endif()

if(WIN32)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "FH2 Radio Wheel requires a Windows x64 toolchain")
    endif()

    include(FetchContent)
    FetchContent_Declare(fh2_platform
        GIT_REPOSITORY https://github.com/Trinculo54/fh2-mod-platform.git
        GIT_TAG 4668520592b68220e5b86eb7c2f0152e9f032b87
        SOURCE_SUBDIR sdk_headers_only
    )
    FetchContent_MakeAvailable(fh2_platform)

    enable_language(RC)
    configure_file(src/version.rc.in version.rc @ONLY)
    add_library(FH2RadioWheel MODULE src/mod.cpp src/runtime.cpp src/wheel_hud.cpp src/station_catalog.cpp "${CMAKE_CURRENT_BINARY_DIR}/version.rc")
    target_include_directories(FH2RadioWheel PRIVATE "${fh2_platform_SOURCE_DIR}/include")
    target_compile_definitions(FH2RadioWheel PRIVATE RADIO_WHEEL_VERSION="${PROJECT_VERSION}")
    target_link_libraries(FH2RadioWheel PRIVATE radio_wheel_selection xmllite shlwapi)
    set_target_properties(FH2RadioWheel PROPERTIES PREFIX "")
    if(MSVC)
        target_compile_options(FH2RadioWheel PRIVATE /Zi)
        target_link_options(FH2RadioWheel PRIVATE /DEBUG:FULL)
    elseif(MINGW)
        target_compile_options(FH2RadioWheel PRIVATE -gcodeview -fms-extensions)
        target_link_options(FH2RadioWheel PRIVATE -static "-Wl,--pdb=$<TARGET_FILE_DIR:FH2RadioWheel>/FH2RadioWheel.pdb")
    endif()
    install(TARGETS FH2RadioWheel RUNTIME DESTINATION fh2-mods LIBRARY DESTINATION fh2-mods)
endif()
