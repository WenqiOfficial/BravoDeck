cmake_minimum_required(VERSION 3.23)
project(BravoDeck VERSION 0.6.1 LANGUAGES CXX RC)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use MSVC and the Windows x64 SDK")
endif()

configure_file(resources/app.rc.in resources/app.rc @ONLY)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_library(deck_core STATIC
    src/app/update_info.cpp
    src/scenes/scene.cpp
    src/audio/endpoint.cpp
    src/audio/playback.cpp
    src/audio/audition.cpp
    src/drivers/bravo.cpp
    src/devices/recovery.cpp
    src/devices/history.cpp
    src/devices/diagnostics.cpp)
target_include_directories(deck_core PUBLIC src)
target_compile_features(deck_core PUBLIC cxx_std_20)
target_compile_definitions(deck_core PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
    WINVER=0x0A00 _WIN32_WINNT=0x0A00 APP_VERSION=L"${PROJECT_VERSION}")
target_compile_options(deck_core PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/permissive-;/EHsc;/Gy;/Gw>")
target_link_libraries(deck_core PUBLIC ole32 uuid shell32 advapi32 cfgmgr32 version bcrypt windowsapp)

add_executable(BravoDeck WIN32
    src/app/main.cpp
    src/app/update.cpp
    src/ui/panel.cpp
    src/ui/scene_page.cpp
    src/ui/placement.cpp
    src/ui/faceplate.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/resources/app.rc")
target_include_directories(BravoDeck PRIVATE resources)
target_link_options(BravoDeck PRIVATE /OPT:REF /OPT:ICF /MANIFEST:EMBED /MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/resources/app.manifest)
target_link_options(BravoDeck PRIVATE /DELAYLOAD:winhttp.dll /DELAYLOAD:bcrypt.dll)
target_link_libraries(BravoDeck PRIVATE deck_core msimg32 windowscodecs winhttp delayimp)

enable_testing()
add_executable(device_selection_tests EXCLUDE_FROM_ALL tests/device_selection.cpp)
target_include_directories(device_selection_tests PRIVATE src)
target_compile_features(device_selection_tests PRIVATE cxx_std_20)
add_test(NAME device_selection COMMAND device_selection_tests)
add_executable(recovery_policy_tests EXCLUDE_FROM_ALL tests/recovery_policy.cpp)
target_include_directories(recovery_policy_tests PRIVATE src)
target_compile_features(recovery_policy_tests PRIVATE cxx_std_20)
add_test(NAME recovery_policy COMMAND recovery_policy_tests)
add_executable(diagnostics_tests EXCLUDE_FROM_ALL tests/diagnostics.cpp)
target_link_libraries(diagnostics_tests PRIVATE deck_core)
add_test(NAME diagnostics COMMAND diagnostics_tests)
add_executable(panel_tests EXCLUDE_FROM_ALL tests/panel.cpp)
target_link_libraries(panel_tests PRIVATE deck_core)
add_test(NAME panel COMMAND panel_tests)
add_executable(scene_tests EXCLUDE_FROM_ALL tests/scenes.cpp)
target_link_libraries(scene_tests PRIVATE deck_core)
add_test(NAME scenes COMMAND scene_tests)
add_executable(update_tests EXCLUDE_FROM_ALL tests/update.cpp)
target_link_libraries(update_tests PRIVATE deck_core)
add_test(NAME update COMMAND update_tests)
