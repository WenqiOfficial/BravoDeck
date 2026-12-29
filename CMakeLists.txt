cmake_minimum_required(VERSION 3.23)
project(BravoDeck VERSION 0.2.2 LANGUAGES CXX RC)
if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use MSVC and the Windows x64 SDK")
endif()

configure_file(resources/app.rc.in resources/app.rc @ONLY)
add_executable(BravoDeck WIN32
    src/app/main.cpp
    src/audio/endpoint.cpp
    src/drivers/bravo.cpp
    src/devices/recovery.cpp
    src/ui/panel.cpp
    src/ui/faceplate.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/resources/app.rc")
target_include_directories(BravoDeck PRIVATE src resources)
target_compile_features(BravoDeck PRIVATE cxx_std_20)
target_compile_definitions(BravoDeck PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
    WINVER=0x0A00 _WIN32_WINNT=0x0A00 APP_VERSION=L"${PROJECT_VERSION}")
set_target_properties(BravoDeck PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_compile_options(BravoDeck PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/permissive-;/EHsc;/Gy;/Gw>")
target_link_options(BravoDeck PRIVATE /OPT:REF /OPT:ICF /MANIFEST:EMBED /MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/resources/app.manifest)
target_link_libraries(BravoDeck PRIVATE ole32 uuid shell32 advapi32 cfgmgr32 msimg32 windowscodecs version)

enable_testing()
add_executable(device_selection_tests EXCLUDE_FROM_ALL tests/device_selection.cpp)
target_include_directories(device_selection_tests PRIVATE src)
target_compile_features(device_selection_tests PRIVATE cxx_std_20)
add_test(NAME device_selection COMMAND device_selection_tests)
add_executable(recovery_policy_tests EXCLUDE_FROM_ALL tests/recovery_policy.cpp)
target_include_directories(recovery_policy_tests PRIVATE src)
target_compile_features(recovery_policy_tests PRIVATE cxx_std_20)
add_test(NAME recovery_policy COMMAND recovery_policy_tests)
