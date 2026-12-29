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

add_executable(test-editor
    editorconfigtest.cpp
    editorcommandstest.cpp
    missionvalidatortest.cpp
    briefingroundtriptest.cpp
    tilerasterizertest.cpp
    entityattributestest.cpp
    entityplacementtest.cpp
    mapscenetest.cpp
    randomattributes.h
    smallmission.h
    testfiles.h
)

target_link_libraries(test-editor PRIVATE
    Catch2::Catch2WithMain
    rs_editor_core
    rs_kernel_test_support
)
add_dependencies(test-editor bundle_resynd_data)

# Only when the Dear ImGui editor is built
if(TARGET rs_imgui_editor_core)
    target_sources(test-editor PRIVATE attributedrafttest.cpp editingscenetest.cpp edithistorytest.cpp missionsavetest.cpp
                   missionsessiontest.cpp mapviewtest.cpp ${CMAKE_SOURCE_DIR}/editor/imgui/map_view.cpp)
    target_link_libraries(test-editor PRIVATE rs_imgui_editor_core rs_imgui)
    # Shell scripts take the place of the game and of the dialogs of the desktop
    if(UNIX)
        target_sources(test-editor PRIVATE folderdialogtest.cpp playtesttest.cpp)
    endif()
endif()

if (MSVC)
    target_compile_options(test-editor PRIVATE /EHsc)
endif ()

add_test(NAME test-editor COMMAND test-editor)
set_tests_properties(test-editor PROPERTIES TIMEOUT 120)
