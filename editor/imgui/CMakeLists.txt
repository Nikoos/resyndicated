#
#  ReSyndicated - a modernized game engine and full map/mission editor for the
#  classic Bullfrog game, Syndicate. ReSyndicated is forked off the open source
#  project, FreeSynd.
#
#   Copyright (C) 2026  mork009 <mork009resynd@gmail.com>
#
#   This program is free software: you can redistribute it and/or
#  modify it under the terms of the GNU General Public License as
#  published by the Free Software Foundation, either version 3 of the
#  License, or (at your option) any later version.
#
#   This program is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
#  See the GNU General Public License for more details.
#
#   You should have received a copy of the GNU General Public License
#  along with this program. If not, see <https://www.gnu.org/licenses/>.
#

include(FetchContent)

FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG        1ddd7ee13d12cf2663ca175141e38398fab39711 # v1.93.1
)
FetchContent_MakeAvailable(imgui)

find_package(SDL3 REQUIRED CONFIG)

# Dear ImGui has no build system. The demo is left out on purpose.
add_library(rs_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(rs_imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR})
target_compile_definitions(rs_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_DISABLE_DEMO_WINDOWS)
target_link_libraries(rs_imgui PUBLIC SDL3::SDL3)

# Without user interface, so that the tests can use it
add_library(rs_imgui_editor_core STATIC
    attribute_draft.cpp
    attribute_draft.h
    editing_scene.cpp
    editing_scene.h
    folder_dialog.cpp
    folder_dialog.h
    mission_session.cpp
    mission_session.h
    playtest.cpp
    playtest.h
)
target_include_directories(rs_imgui_editor_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(rs_imgui_editor_core PUBLIC rs_editor_core PRIVATE resynd_warnings SDL3::SDL3)

# The font comes with Dear ImGui, which also has the tool to put it in the program
add_executable(rs_font_to_header ${imgui_SOURCE_DIR}/misc/fonts/binary_to_compressed_c.cpp)
set(font_header "${CMAKE_CURRENT_BINARY_DIR}/fonts/roboto_medium.h")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/fonts")
add_custom_command(OUTPUT "${font_header}"
    COMMAND rs_font_to_header -u8 "${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf" roboto_medium > "${font_header}"
    DEPENDS rs_font_to_header "${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf"
    VERBATIM)

add_executable(resynd_editor_imgui
    main.cpp
    attribute_form.cpp
    attribute_form.h
    editor_window.cpp
    editor_window.h
    icons.cpp
    icons.h
    map_view.cpp
    map_view.h
    theme.cpp
    theme.h
    "${font_header}"
)
target_include_directories(resynd_editor_imgui SYSTEM PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/fonts")
target_link_libraries(resynd_editor_imgui PRIVATE resynd_warnings rs_imgui_editor_core rs_imgui)
# The bundled data is copied there
set_target_properties(resynd_editor_imgui PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/editor")
# The desktop finds the name and the icon of a window in the file that has the identifier of the application
configure_file(desktop_entry.desktop.in "${CMAKE_BINARY_DIR}/editor/io.github.mork009.resyndicated.editor.desktop" @ONLY)
# The editor starts the game to test a mission
add_dependencies(resynd_editor_imgui bundle_resynd_data resynd_game)
