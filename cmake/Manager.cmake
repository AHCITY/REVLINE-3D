# SDL3 and desktop compatibility OpenGL are already used by the game.
include(FetchContent)
FetchContent_Declare(imgui
  URL https://codeload.github.com/ocornut/imgui/tar.gz/6d910d5487d11ca567b61c7824b0c78c569d62f0
  URL_HASH SHA256=b715a3226320aaebaea79dc6af6405ae37cdcb479817fddaef12a17d8bd15a3a)
FetchContent_Declare(miniz
  URL https://codeload.github.com/richgel999/miniz/tar.gz/174573d60290f447c13a2b1b3405de2b96e27d6c
  URL_HASH SHA256=3cb61250e4ec1890423273fe58752f1e63d9a6d0c3b58dea61e6fe6c82d6d349
  SOURCE_SUBDIR unused) # Compile only the C library, no samples or installation.
FetchContent_MakeAvailable(imgui miniz)
file(WRITE "${miniz_BINARY_DIR}/miniz_export.h" "#pragma once\n#define MINIZ_EXPORT\n")
add_library(manager_zip STATIC
  ${miniz_SOURCE_DIR}/miniz.c ${miniz_SOURCE_DIR}/miniz_zip.c
  ${miniz_SOURCE_DIR}/miniz_tdef.c ${miniz_SOURCE_DIR}/miniz_tinfl.c)
target_include_directories(manager_zip PUBLIC ${miniz_SOURCE_DIR} ${miniz_BINARY_DIR})
target_compile_definitions(manager_zip PUBLIC MINIZ_NO_STDIO MINIZ_NO_ZLIB_COMPATIBLE_NAMES)

add_library(manager_gui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl2.cpp)
target_include_directories(manager_gui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(manager_gui PUBLIC SDL3::SDL3 OpenGL::GL)
target_compile_definitions(manager_gui PUBLIC IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS)

# Keep the existing rasterised Tabler icons embedded. See Credits.md.
set(icons "// Generated from manager/native/icons\n")
foreach(icon layout_grid list star command settings tool stack_2 package plus check arrow_up arrow_down car road archive x device_floppy palette menu_2 code circle_check alert_triangle logo chevron_left chevron_right download external_link filter folder_plus photo player_play refresh search trash)
  set(png "${CMAKE_CURRENT_SOURCE_DIR}/manager/native/icons/${icon}.png")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${png}")
  file(READ "${png}" data HEX)
  string(REGEX REPLACE ".." "0x\\0," data "${data}")
  string(APPEND icons "static constexpr unsigned char ${icon}[] = {${data}};\n")
endforeach()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/ManagerIcons.h" CONTENT "${icons}" @ONLY)
add_executable(RevlineManager WIN32 manager/native/App.cpp manager/native/Music.cpp manager/native/Library.cpp
  manager/native/Gallery.cpp manager/native/Profiles.cpp manager/native/Workshop.cpp
  tests/ProfileChecks.cpp tests/WorkshopChecks.cpp tests/ManagerChecks.cpp)
target_include_directories(RevlineManager PRIVATE manager/native ${CMAKE_CURRENT_BINARY_DIR} ${stb_SOURCE_DIR})
target_compile_features(RevlineManager PRIVATE cxx_std_17)
# Link only the decoder. Keep upstream tools out of the default build.
FetchContent_Declare(wallwebp
  GIT_REPOSITORY https://github.com/webmproject/libwebp.git
  GIT_TAG 4fa21912338357f89e4fd51cf2368325b59e9bd9
  SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(wallwebp)
foreach(tool ANIM_UTILS CWEBP DWEBP GIF2WEBP IMG2WEBP VWEBP WEBPINFO LIBWEBPMUX WEBPMUX EXTRAS)
  set(WEBP_BUILD_${tool} OFF CACHE BOOL "" FORCE)
endforeach()
add_subdirectory("${wallwebp_SOURCE_DIR}" "${wallwebp_BINARY_DIR}" EXCLUDE_FROM_ALL)
target_link_libraries(RevlineManager PRIVATE rev_render manager_gui manager_zip webpdecoder)
install(FILES "${wallwebp_SOURCE_DIR}/COPYING" DESTINATION licenses RENAME WebP.txt COMPONENT Player)
if(WIN32)
  target_link_options(RevlineManager PRIVATE -municode)
  target_sources(RevlineManager PRIVATE manager/native/Manager.rc)
  target_compile_definitions(RevlineManager PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_include_directories(RevlineManager PRIVATE assets)
endif()
install(FILES "${imgui_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME Dear-ImGui.txt COMPONENT Player)
install(FILES "${stb_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME stb.txt COMPONENT Player)
install(FILES "${miniz_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME miniz.txt COMPONENT Player)
