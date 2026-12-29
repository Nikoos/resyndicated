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

#include "editing_scene.h"

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <utility>

#include "sprite_rasterizer.h"
#include "tile_rasterizer.h"
#include "rs-kernel/model/vehicle.h"

namespace rs_imgui_editor {

using rs_knl::TilePoint;
using namespace rs_win_editor;

namespace {

constexpr uint8_t kDefaultBrush = 5;
//! Distance in pixels before a click becomes a movement
constexpr int kDragThreshold = 5;
constexpr int kTileSize = 256;
constexpr uint32_t kSelectionColor = 0xFFFFD700;
constexpr uint32_t kPaintColor = 0xFF00FF80;
constexpr uint8_t kPreviewAlpha = 170;

bool isSameCell(const TilePoint &a, const TilePoint &b) {
    return a.tx == b.tx && a.ty == b.ty && a.tz == b.tz;
}

bool isSamePosition(const TilePoint &a, const TilePoint &b) {
    return isSameCell(a, b) && a.ox == b.ox && a.oy == b.oy && a.oz == b.oz;
}

//! Adds the movement of the mouse, given by two points of the map, to a position
TilePoint translate(const TilePoint &position, const TilePoint &from, const TilePoint &to) {
    const int x = (position.tx + to.tx - from.tx) * kTileSize + position.ox + to.ox - from.ox;
    const int y = (position.ty + to.ty - from.ty) * kTileSize + position.oy + to.oy - from.oy;
    if (x < 0 || y < 0) {
        return TilePoint(-1, -1, position.tz);
    }
    return TilePoint(x / kTileSize, y / kTileSize, position.tz, x % kTileSize, y % kTileSize, position.oz);
}

template <class Get>
bool contains(size_t count, Get get, const rs_knl::MapObject *pObject) {
    for (size_t i = 0; i < count; ++i) {
        if (get(i) == pObject) return true;
    }
    return false;
}

//! Only compares the pointers, because the object may not exist any more
bool isInMission(rs_knl::Mission &mission, const rs_knl::MapObject *pObject) {
    return contains(mission.numPeds(), [&](size_t i) { return mission.ped(i); }, pObject) ||
           contains(mission.numVehicles(), [&](size_t i) { return mission.vehicle(i); }, pObject) ||
           contains(mission.numStatics(), [&](size_t i) { return mission.statics(i); }, pObject) ||
           contains(mission.numWeaponsOnGround(), [&](size_t i) { return mission.weaponOnGround(i); }, pObject);
}

} // namespace

EditingScene::EditingScene(EditorCommandStack &commands) : commands_(commands), brush_(kDefaultBrush) {}

void EditingScene::setMission(rs_knl::Mission *pMission, int missionId) {
    // The previous mission may already be destroyed, so there is nothing to restore
    drag_ = Drag::None;
    stroke_.clear();
    hasTarget_ = false;
    targetSelected_ = nullptr;
    hasSelectedTile_ = false;
    MapScene::setMission(pMission, missionId);
}

void EditingScene::setTool(Tool tool) {
    cancel();
    tool_ = tool;
    clearSelection();
    // The painting tools choose the layer again, until the user changes it
    setManualLayerOverride(false);
}

void EditingScene::setBrush(uint8_t tileId) {
    cancel();
    brush_ = tileId;
    viewChanged();
}

void EditingScene::setPlacement(const EntityPlacement &placement) {
    placement_ = placement;
    viewChanged();
}

void EditingScene::setLayerAutomatic(bool isAutomatic) {
    cancel();
    if (!isAutomatic) setActiveZ(activeZ());
    setAutoLayerSwitchingEnabled(isAutomatic);
}

// --- Map ---

int EditingScene::highestTileZ() const {
    return std::max(mission()->map()->maxTz() - 2, 0);
}

int EditingScene::highestTargetZ() const {
    return tool_ == Tool::Place ? mission()->map()->maxTz() - 1 : highestTileZ();
}

bool EditingScene::isOnMap(const TilePoint &tile, int highestZ) const {
    const rs_knl::Map *pMap = mission()->map();
    return tile.tx >= 0 && tile.tx < pMap->maxTx() && tile.ty >= 0 && tile.ty < pMap->maxTy() && tile.tz >= 0 &&
           tile.tz <= highestZ;
}

int EditingScene::tileIdAt(const TilePoint &tile) const {
    return mission()->map()->getTileIdAt(tile.tx, tile.ty, tile.tz);
}

bool EditingScene::run(std::unique_ptr<IEditorCommand> pCommand) {
    const bool isDone = commands_.pushAndExecute(std::move(pCommand));
    viewChanged();
    return isDone;
}

// --- Selection ---

void EditingScene::setSelectedEntity(rs_knl::ShootableMapObject *pObj) {
    cancel();
    hasSelectedTile_ = false;
    MapScene::setSelectedEntity(pObj);
}

void EditingScene::clearSelection() {
    setSelectedEntity(nullptr);
}

void EditingScene::checkSelection() {
    if (targetSelected_ && !isInMission(*mission(), targetSelected_)) {
        targetSelected_ = nullptr;
    }
    if (hasSelectedTile_ && tileIdAt(selectedTile_) == 0) {
        hasSelectedTile_ = false;
    }
    viewChanged();
}

void EditingScene::undo() {
    cancel();
    if (mission() && commands_.canUndo()) {
        commands_.undo();
        checkSelection();
    }
}

void EditingScene::redo() {
    cancel();
    if (mission() && commands_.canRedo()) {
        commands_.redo();
        checkSelection();
    }
}

void EditingScene::deleteSelection() {
    cancel();
    if (!mission()) return;

    if (hasSelectedTile_) {
        const int oldTile = tileIdAt(selectedTile_);
        const uint8_t emptyTile = getEmptyTileIdForCell(mission()->map(), selectedTile_.tx, selectedTile_.ty, selectedTile_.tz);
        if (oldTile != emptyTile) {
            run(std::make_unique<PaintTileCommand>(mission()->map(), selectedTile_.tx, selectedTile_.ty, selectedTile_.tz,
                                                   static_cast<uint8_t>(oldTile), emptyTile));
        }
        clearSelection();
        return;
    }

    rs_knl::ShootableMapObject *pEntity = selectedEntity();
    clearSelection();
    if (auto *pPed = dynamic_cast<rs_knl::PedInstance *>(pEntity)) {
        run(std::make_unique<DeletePedCommand>(mission(), pPed));
    } else if (auto *pVehicle = dynamic_cast<rs_knl::Vehicle *>(pEntity)) {
        run(std::make_unique<DeleteVehicleCommand>(mission(), pVehicle));
    } else if (auto *pStatic = dynamic_cast<rs_knl::Static *>(pEntity)) {
        run(std::make_unique<DeleteStaticCommand>(mission(), pStatic));
    } else if (auto *pWeapon = dynamic_cast<rs_knl::WeaponInstance *>(pEntity)) {
        run(std::make_unique<DeleteWeaponCommand>(mission(), pWeapon));
    }
}

void EditingScene::moveSelection(int deltaZ) {
    cancel();
    if (!mission()) return;

    if (hasSelectedTile_) {
        TilePoint destination = selectedTile_;
        destination.tz += deltaZ;
        if (isOnMap(destination)) {
            run(std::make_unique<MoveTileCommand>(mission()->map(), selectedTile_.tx, selectedTile_.ty, selectedTile_.tz,
                                                  destination.tx, destination.ty, destination.tz));
            selectedTile_ = destination;
        }
    } else if (hasSelectedEntity()) {
        const TilePoint position = selectedEntity()->position();
        TilePoint destination = position;
        destination.tz += deltaZ;
        if (destination.tz >= 0 && destination.tz < mission()->map()->maxTz()) {
            run(std::make_unique<MoveEntityCommand>(selectedEntity(), position, destination, mission()));
        }
    }
}

// --- Mouse ---

TilePoint EditingScene::pointAt(int x, int y, int z) const {
    TilePoint point = screenToMapPointAtZ(x, y, z);
    // The conversion rounds towards zero: just before the first tile, it gives this tile with a negative offset
    if (point.ox < 0) {
        point.ox += kTileSize;
        --point.tx;
    }
    if (point.oy < 0) {
        point.oy += kTileSize;
        --point.ty;
    }
    return point;
}

void EditingScene::updateTarget(int x, int y) {
    const TilePoint previous = currentTilePos_;
    const bool hadTarget = hasTarget_;

    if (isLayerTool()) {
        // A stroke or a box stays on the layer where it began
        if (drag_ == Drag::None) {
            TilePoint tile;
            if (isSliceView()) {
                // The slice must not move with the mouse
                currentTilePos_ = pointAt(x, y, std::min(activeZ(), highestTargetZ()));
            } else if (isLayerAutomatic() && findTileAtScreen(x, y, &tile)) {
                // On top of what is under the mouse
                activeZ_ = std::min(tile.tz + 1, highestTargetZ());
                // An entity can be anywhere on the tile
                const TilePoint point = pointAt(x, y, tile.tz);
                currentTilePos_ = TilePoint(tile.tx, tile.ty, activeZ_, point.ox, point.oy);
            } else {
                activeZ_ = std::min(explicitSelectedZ(), highestTargetZ());
                currentTilePos_ = pointAt(x, y, activeZ_);
            }
        } else {
            // The first tile is the one under the mouse, which may be on another layer: only follow the movement
            currentTilePos_ = pointAt(x, y, dragStart_.tz);
            currentTilePos_.tx += dragStart_.tx - pressPoint_.tx;
            currentTilePos_.ty += dragStart_.ty - pressPoint_.ty;
        }
        hasTarget_ = isOnMap(currentTilePos_, highestTargetZ());
    } else {
        TilePoint tile;
        hasTarget_ = findTileAtScreen(x, y, &tile);
        if (hasTarget_) currentTilePos_ = tile;
    }

    const bool isSame = tool_ == Tool::Place ? isSamePosition(previous, currentTilePos_) : isSameCell(previous, currentTilePos_);
    if (hasTarget_ != hadTarget || !isSame) {
        overlaysChanged();
    }
}

void EditingScene::hover(int x, int y) {
    if (!mission()) return;
    updateTarget(x, y);

    if (std::abs(x - pressPosition_.x) >= kDragThreshold || std::abs(y - pressPosition_.y) >= kDragThreshold) {
        hasMoved_ = true;
    }
    switch (drag_) {
    case Drag::Entity:
        if (hasMoved_) dragEntity(x, y);
        break;
    case Drag::Tile:
        if (hasMoved_) dragTile(x, y);
        break;
    case Drag::Stroke:
        extendStroke();
        break;
    case Drag::Box:
        if (hasTarget_) dragEnd_ = currentTilePos_;
        break;
    case Drag::None:
        break;
    }
}

void EditingScene::press(int x, int y) {
    if (!mission()) return;
    cancel();
    updateTarget(x, y);
    pressPosition_ = { x, y };
    hasMoved_ = false;

    switch (tool_) {
    case Tool::SelectEntity:
        pressEntity(x, y);
        break;
    case Tool::SelectTile:
        pressTile(x, y);
        break;
    case Tool::Pencil:
    case Tool::BoxFill:
        if (!hasTarget_) return;
        dragStart_ = dragEnd_ = lastStrokeCell_ = currentTilePos_;
        pressPoint_ = pointAt(x, y, dragStart_.tz);
        drag_ = tool_ == Tool::Pencil ? Drag::Stroke : Drag::Box;
        if (drag_ == Drag::Stroke) paintCell(currentTilePos_.tx, currentTilePos_.ty);
        break;
    case Tool::Place:
        if (!hasTarget_ || !placement_.pTemplate) return;
        if (auto *pPlaced = placeEntity(commands_, *mission(), placement_, currentTilePos_, problem_)) {
            setSelectedEntity(pPlaced);
        }
        break;
    }
    viewChanged();
}

void EditingScene::pressEntity(int x, int y) {
    const std::vector<rs_knl::ShootableMapObject *> entities = hitTestAllEntitiesAtScreen(x, y);
    if (entities.empty()) {
        clearSelection();
        return;
    }
    // Click again to select the next one of the entities that overlap
    auto it = std::find(entities.begin(), entities.end(), selectedEntity());
    if (it == entities.end() || ++it == entities.end()) it = entities.begin();
    setSelectedEntity(*it);

    drag_ = Drag::Entity;
    dragStart_ = selectedEntity()->position();
    pressPoint_ = pointAt(x, y, dragStart_.tz);
}

void EditingScene::pressTile(int x, int y) {
    clearSelection();
    if (!hasTarget_ || !isOnMap(currentTilePos_)) return;

    hasSelectedTile_ = true;
    selectedTile_ = currentTilePos_;
    brush_ = static_cast<uint8_t>(tileIdAt(selectedTile_));

    drag_ = Drag::Tile;
    dragStart_ = dragEnd_ = selectedTile_;
    pressPoint_ = pointAt(x, y, selectedTile_.tz);
}

bool EditingScene::isDragged(const rs_knl::PedInstance *pPed) const {
    return drag_ == Drag::Entity && pPed == targetSelected_;
}

void EditingScene::setDraggedPosition(const TilePoint &position) {
    selectedEntity()->setPosition(position);
    viewChanged();
}

void EditingScene::dragEntity(int x, int y) {
    const TilePoint position = translate(dragStart_, pressPoint_, pointAt(x, y, dragStart_.tz));
    const rs_knl::Map *pMap = mission()->map();
    if (rs_win_editor::isEntityPosition(*pMap, position.tx, position.ty)) {
        setDraggedPosition(position);
    }
}

void EditingScene::dragTile(int x, int y) {
    const TilePoint mouse = pointAt(x, y, dragStart_.tz);
    const TilePoint destination(dragStart_.tx + mouse.tx - pressPoint_.tx, dragStart_.ty + mouse.ty - pressPoint_.ty, dragStart_.tz);
    if (isOnMap(destination)) {
        dragEnd_ = destination;
        overlaysChanged();
    }
}

void EditingScene::paintCell(int tx, int ty) {
    const TilePoint cell(tx, ty, dragStart_.tz);
    if (!isOnMap(cell)) return;
    const int oldTile = tileIdAt(cell);
    if (oldTile == brush_) return;
    stroke_.push_back({ tx, ty, cell.tz, static_cast<uint8_t>(oldTile) });
    mission()->map()->setTileAt(tx, ty, cell.tz, brush_);
    viewChanged();
}

void EditingScene::extendStroke() {
    if (isSameCell(currentTilePos_, lastStrokeCell_)) return;
    // The mouse may jump over several tiles between two frames
    const int dx = currentTilePos_.tx - lastStrokeCell_.tx;
    const int dy = currentTilePos_.ty - lastStrokeCell_.ty;
    const int count = std::max(std::abs(dx), std::abs(dy));
    for (int i = 1; i <= count; ++i) {
        paintCell(lastStrokeCell_.tx + dx * i / count, lastStrokeCell_.ty + dy * i / count);
    }
    lastStrokeCell_ = currentTilePos_;
}

void EditingScene::release(bool isCopy) {
    const Drag drag = std::exchange(drag_, Drag::None);
    if (drag == Drag::None || !mission()) return;
    rs_knl::Map *pMap = mission()->map();

    switch (drag) {
    case Drag::Entity: {
        const TilePoint destination = selectedEntity()->position();
        if (!isSamePosition(destination, dragStart_)) {
            run(std::make_unique<MoveEntityCommand>(selectedEntity(), dragStart_, destination, mission()));
        }
        break;
    }
    case Drag::Tile:
        if (!isSameCell(dragStart_, dragEnd_)) {
            run(std::make_unique<MoveTileCommand>(pMap, dragStart_.tx, dragStart_.ty, dragStart_.tz,
                                                  dragEnd_.tx, dragEnd_.ty, dragEnd_.tz, isCopy));
            selectedTile_ = dragEnd_;
        }
        break;
    case Drag::Stroke:
        if (!stroke_.empty()) {
            run(std::make_unique<PaintStrokeCommand>(pMap, std::exchange(stroke_, {}), brush_));
        }
        break;
    case Drag::Box:
        run(std::make_unique<BoxFillTilesCommand>(pMap, dragStart_.tx, dragStart_.ty, dragEnd_.tx, dragEnd_.ty,
                                                  dragStart_.tz, brush_));
        break;
    case Drag::None:
        break;
    }
    viewChanged();
}

void EditingScene::cancel() {
    const Drag drag = std::exchange(drag_, Drag::None);
    if (drag == Drag::None || !mission()) return;

    if (drag == Drag::Entity) {
        setDraggedPosition(dragStart_);
    }
    for (const auto &cell : std::exchange(stroke_, {})) {
        mission()->map()->setTileAt(cell.tx, cell.ty, cell.tz, cell.oldTile);
    }
    viewChanged();
}

// --- Drawing ---

void EditingScene::renderTilePreview(uint32_t *pixels, const TilePoint &tile, uint8_t tileId, uint32_t color) {
    const Point2D center = mapPointToScreen(tile);
    if (tileId != 0) {
        TileRasterizer::instance().drawTileScaledAlpha(pixels, viewWidth(), viewHeight(), tileId,
                                                       center.x - static_cast<int>(32 * zoom()),
                                                       center.y - static_cast<int>(16 * zoom()), zoom(), kPreviewAlpha);
    }
    drawDiamondOutline(pixels, viewWidth(), viewHeight(), center.x, center.y, color);
}

void EditingScene::renderEntityPreview(uint32_t *pixels) {
    const Point2D anchor = entityPointToScreen(currentTilePos_);
    // The agents wear the color of their faction
    int factionId = -1;
    if (isAgent(*placement_.pTemplate)) factionId = placement_.isPlayerAgent ? 0 : placement_.factionId;
    SpriteRasterizer::instance().drawAnimFrame(pixels, viewWidth(), viewHeight(), placementAnimation(placement_), 0,
                                               anchor.x, anchor.y, zoom(), kPreviewAlpha, factionId);
    drawDiamondOutline(pixels, viewWidth(), viewHeight(), anchor.x, anchor.y, kPaintColor);
}

void EditingScene::renderOverlays(uint32_t *pixels) {
    if (!mission()) return;
    renderSelectedEntityBox(pixels);

    if (hasSelectedTile_) {
        const Point2D center = mapPointToScreen(selectedTile_);
        drawDiamondOutline(pixels, viewWidth(), viewHeight(), center.x, center.y, kSelectionColor);
        if (drag_ == Drag::Tile && !isSameCell(dragStart_, dragEnd_)) {
            renderTilePreview(pixels, dragEnd_, static_cast<uint8_t>(tileIdAt(dragStart_)), kPaintColor);
        }
    }
    if (drag_ == Drag::Box) {
        const auto [minX, maxX] = std::minmax(dragStart_.tx, dragEnd_.tx);
        const auto [minY, maxY] = std::minmax(dragStart_.ty, dragEnd_.ty);
        // From back to front
        for (int ty = minY; ty <= maxY; ++ty) {
            for (int tx = minX; tx <= maxX; ++tx) {
                renderTilePreview(pixels, TilePoint(tx, ty, dragStart_.tz), brush_, kPaintColor);
            }
        }
    } else if (isPaintingTool() && hasTarget_) {
        renderTilePreview(pixels, currentTilePos_, drag_ == Drag::None ? brush_ : 0, kPaintColor);
    } else if (tool_ == Tool::Place && hasTarget_ && placement_.pTemplate) {
        renderEntityPreview(pixels);
    }
}

} // namespace rs_imgui_editor
