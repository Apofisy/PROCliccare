cmake_minimum_required(VERSION 3.20)
project(ProCliccare C CXX RC)

if(NOT WIN32)
    message(FATAL_ERROR "Pro Cliccare needs Windows.")
endif()

# shot.cpp is C++ only because GDI+ has no C header.
add_executable(ProCliccare WIN32
    src/main.c src/json.c src/config.c src/shot.cpp res/app.rc)
target_compile_features(ProCliccare PRIVATE c_std_11)
target_compile_definitions(ProCliccare PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
set_property(TARGET ProCliccare PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_link_libraries(ProCliccare PRIVATE user32 gdi32 shell32 comdlg32 ole32 gdiplus shlwapi advapi32 comctl32 dwmapi)
if(MSVC)
    target_compile_options(ProCliccare PRIVATE /W4 /utf-8 $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
    target_link_options(ProCliccare PRIVATE /MANIFEST:NO)
endif()
set_target_properties(ProCliccare PROPERTIES OUTPUT_NAME "ProCliccare")
