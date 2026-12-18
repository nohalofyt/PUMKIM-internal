cmake_minimum_required(VERSION 3.20)
project(PUMKIM_internal LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

if(WIN32)
    enable_language(RC)
endif()

if(MSVC)
    add_compile_options(/W3 /MP /permissive- /utf-8 /Zc:__cplusplus)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra -Wno-unused-parameter)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Link runtime estaticamente no MinGW para o EXE/DLL rodarem sem libstdc++-6.dll,
# libgcc_s_seh-1.dll e libwinpthread-1.dll no processo alvo.
if(MINGW)
    add_link_options(-static -static-libgcc -static-libstdc++)
endif()

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# MinHook (v1.3.3 has no CMakeLists.txt; build sources directly)
FetchContent_Declare(
    minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG        v1.3.3
)
FetchContent_GetProperties(minhook)
if(NOT minhook_POPULATED)
    FetchContent_Populate(minhook)
endif()
if(NOT TARGET minhook)
    add_library(minhook STATIC
        ${minhook_SOURCE_DIR}/src/buffer.c
        ${minhook_SOURCE_DIR}/src/hook.c
        ${minhook_SOURCE_DIR}/src/trampoline.c
        ${minhook_SOURCE_DIR}/src/hde/hde64.c
    )
    target_include_directories(minhook PUBLIC
        ${minhook_SOURCE_DIR}/include
        ${minhook_SOURCE_DIR}/src
    )
endif()

# Dear ImGui (docking branch not required; stable tag)
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.5
)
FetchContent_MakeAvailable(imgui)

# ImGui static lib
set(IMGUI_DIR ${imgui_SOURCE_DIR})
add_library(imgui_lib STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui_lib PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui_lib PUBLIC d3d11 dxgi)
target_compile_definitions(imgui_lib PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)

# stb_image for loading JPG textures
FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG        master
)
FetchContent_MakeAvailable(stb)
add_library(stb_image INTERFACE)
target_include_directories(stb_image INTERFACE ${stb_SOURCE_DIR})

# PUMKIM internal DLL
file(GLOB_RECURSE PUMKIM_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp
)
# Exclude loader sources from the DLL
list(FILTER PUMKIM_SOURCES EXCLUDE REGEX ".*/src/loader/.*")

add_library(PUMKIM_internal SHARED ${PUMKIM_SOURCES})

target_include_directories(PUMKIM_internal PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/game
    ${CMAKE_CURRENT_SOURCE_DIR}/src/hooks
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
    ${CMAKE_CURRENT_SOURCE_DIR}/src/util
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${minhook_SOURCE_DIR}/include
)

target_link_libraries(PUMKIM_internal PRIVATE
    minhook
    imgui_lib
    stb_image
    d3d11
    dxgi
    d3dcompiler
    dwmapi
    user32
    gdi32
    shell32
    psapi
)

if(MSVC)
    target_compile_options(PUMKIM_internal PRIVATE /EHsc)
    # Avoid __declspec(dllexport) noise; we only need a DLL
    set_target_properties(PUMKIM_internal PROPERTIES OUTPUT_NAME "PUMKIM_internal")
endif()

# Embed da DLL dentro do loader (single-EXE) via recurso Win32 (.rc)
set(PUMKIM_DLL_RC "${CMAKE_CURRENT_BINARY_DIR}/generated/pumkim_dll.rc")
add_custom_command(
    OUTPUT "${PUMKIM_DLL_RC}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/generated"
    COMMAND ${CMAKE_COMMAND}
        -DINPUT_DLL=$<TARGET_FILE:PUMKIM_internal>
        -DOUTPUT_FILE=${PUMKIM_DLL_RC}
        -DLOGO_FILE=${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_amongus.jpg
        -DBG_FILE=${CMAKE_CURRENT_SOURCE_DIR}/assets/background_light.jpg
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/make_dll_rc.cmake"
    DEPENDS PUMKIM_internal
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/make_dll_rc.cmake"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon_amongus.jpg"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/background_light.jpg"
    COMMENT "Gerando resource RC da DLL"
    VERBATIM
)
add_custom_target(PUMKIM_embed_dll DEPENDS "${PUMKIM_DLL_RC}")

# Loader (console .exe) - injeta PUMKIM_internal.dll no Among Us.exe
add_executable(PUMKIM_loader
    ${CMAKE_CURRENT_SOURCE_DIR}/src/loader/main.cpp
    ${PUMKIM_DLL_RC}
)
add_dependencies(PUMKIM_loader PUMKIM_embed_dll)
target_compile_definitions(PUMKIM_loader PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE PUMKIM_HAVE_EMBEDDED_DLL=1 PUMKIM_EMBEDDED_DLL_RESOURCE_ID=101)
if(MSVC)
    target_compile_options(PUMKIM_loader PRIVATE /EHsc)
else()
    # wmain entrypoint on MinGW
    target_link_options(PUMKIM_loader PRIVATE -municode)
endif()
set_target_properties(PUMKIM_loader PROPERTIES OUTPUT_NAME "PUMKIM")

# Copy assets next to the built DLL
add_custom_command(TARGET PUMKIM_internal POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:PUMKIM_internal>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:PUMKIM_internal>/assets"
    COMMENT "Copiando assets do PUMKIM"
)
