/*
 *  ReSyndicated - a modernized game engine and full map/mission editor for the
 *  classic Bullfrog game, Syndicate. ReSyndicated is forked off the open source
 *  project, FreeSynd.
 *
 *   Copyright (C) 2026  mork009 <mork009resynd@gmail.com>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#ifndef EDITOR_IMGUI_EDITING_SCENE_H_
#define EDITOR_IMGUI_EDITING_SCENE_H_

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "editor_commands.h"
#include "entity_attributes.h"
#include "entity_placement.h"
#include "map_scene.h"

namespace rs_imgui_editor {

enum class Tool {
    SelectEntity,
    SelectTile,
    Pencil,
    BoxFill,
    Place
};

/*!
 * A map which can be changed with the mouse. It does not depend on the user
 * interface: the positions are in pixels of the view.
 *
 * All changes go through the undo history. While a button is held, the scene
 * only shows what the command will do when it is released.
 */
class EditingScene : public rs_win_editor::MapScene {
public:
    explicit EditingScene(rs_win_editor::EditorCommandStack &commands);

    //! The history must have been cleared if the mission is another one
    void setMission(rs_knl::Mission *pMission, int missionId) override;

    Tool tool() const { return tool_; }
    void setTool(Tool tool);
    bool isPaintingTool() const { return tool_ == Tool::Pencil || tool_ == Tool::BoxFill; }

    //! True for the tools that work on a layer, automatic or not, instead of what is under the mouse
    bool isLayerTool() const { return isPaintingTool() || tool_ == Tool::Place; }

    const rs_win_editor::EntityPlacement &placement() const { return placement_; }
    //! Sets the entity that the Place tool adds
    void setPlacement(const rs_win_editor::EntityPlacement &placement);
    //! Returns why the last entity could not be placed or changed, only once. Empty if there was no problem.
    std::string takeProblem() { return std::exchange(problem_, {}); }

    uint8_t brush() const { return brush_; }
    //! Sets the tile that the painting tools use
    void setBrush(uint8_t tileId);

    //! True if the painting tools paint on top of the tile under the mouse
    bool isLayerAutomatic() const { return isAutoLayerSwitchingEnabled() && !isManualLayerOverride(); }
    //! Without the automatic layer, the current one is kept
    void setLayerAutomatic(bool isAutomatic);

    //! Moves the mouse, with or without a button held
    void hover(int x, int y);
    void press(int x, int y);
    //! \param isCopy keeps the original of a dragged tile
    void release(bool isCopy = false);
    //! Forgets what was started with press()
    void cancel();
    bool isBusy() const { return drag_ != Drag::None; }

    //! True when the mouse is over the map
    bool hasTarget() const { return hasTarget_; }
    //! The tile under the mouse, or the cell that a painting tool changes
    const rs_knl::TilePoint &target() const { return currentTilePos_; }

    void setSelectedEntity(rs_knl::ShootableMapObject *pObj) override;
    bool hasSelectedTile() const { return hasSelectedTile_; }
    const rs_knl::TilePoint &selectedTile() const { return selectedTile_; }
    bool hasSelection() const { return hasSelectedEntity() || hasSelectedTile_; }
    void clearSelection();
    void deleteSelection();
    //! Changes the selected entity. Returns false if it is not possible: see takeProblem().
    bool setAttributes(const rs_win_editor::EntityAttributes &attributes);
    //! Moves the selection to another layer
    void moveSelection(int deltaZ);

    void undo();
    void redo();

    //! Draws the selection and the preview of the current tool over the map
    void renderOverlays(uint32_t *pixels);

protected:
    bool isDragged(const rs_knl::PedInstance *pPed) const override;
    //! Called instead of viewChanged() when the mission and the camera are the same: renderMap() is not needed
    virtual void overlaysChanged() { viewChanged(); }

private:
    enum class Drag { None, Entity, Tile, Stroke, Box };

    //! The layers that are saved: the top one of the map is only used by the game
    int highestTileZ() const;
    bool isOnMap(const rs_knl::TilePoint &tile) const { return isOnMap(tile, highestTileZ()); }
    bool isOnMap(const rs_knl::TilePoint &tile, int highestZ) const;
    //! The entities can be on the top layer
    int highestTargetZ() const;
    int tileIdAt(const rs_knl::TilePoint &tile) const;
    bool run(std::unique_ptr<rs_win_editor::IEditorCommand> pCommand);
    //! Clears the selection if the last undo or redo removed it from the mission
    void checkSelection();

    //! Like screenToMapPointAtZ(), but exact on the edges of the map
    rs_knl::TilePoint pointAt(int x, int y, int z) const;
    void updateTarget(int x, int y);
    void pressEntity(int x, int y);
    void pressTile(int x, int y);
    void dragEntity(int x, int y);
    void dragTile(int x, int y);
    void setDraggedPosition(const rs_knl::TilePoint &position);
    void extendStroke();
    void paintCell(int tx, int ty);
    void renderEntityPreview(uint32_t *pixels);
    void renderTilePreview(uint32_t *pixels, const rs_knl::TilePoint &tile, uint8_t tileId, uint32_t color);

    rs_win_editor::EditorCommandStack &commands_;
    Tool tool_ = Tool::SelectEntity;
    uint8_t brush_;
    rs_win_editor::EntityPlacement placement_;
    std::string problem_;
    bool hasTarget_ = false;

    bool hasSelectedTile_ = false;
    rs_knl::TilePoint selectedTile_;

    Drag drag_ = Drag::None;
    //! A click must not move anything if the mouse trembles
    bool hasMoved_ = false;
    Point2D pressPosition_ = { 0, 0 };
    //! Position on the map of the mouse when the button was pressed
    rs_knl::TilePoint pressPoint_;
    //! Where the dragged object was, or the first corner of the box
    rs_knl::TilePoint dragStart_;
    //! Where the dragged tile goes, or the other corner of the box
    rs_knl::TilePoint dragEnd_;
    //! The cells that are already painted by the current stroke
    std::vector<rs_win_editor::PaintStrokeCommand::Cell> stroke_;
    rs_knl::TilePoint lastStrokeCell_;
};

} // namespace rs_imgui_editor

#endif // EDITOR_IMGUI_EDITING_SCENE_H_
