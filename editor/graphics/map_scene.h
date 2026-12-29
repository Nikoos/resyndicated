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

#ifndef EDITOR_MAP_SCENE_H_
#define EDITOR_MAP_SCENE_H_

#include <cstdint>
#include <vector>

#include "rs-engine/enginecommon.h"
#include "rs-kernel/model/map.h"
#include "rs-kernel/model/mission.h"
#include "rs-kernel/model/position.h"

namespace rs_win_editor {

/*!
 * Draws a mission in memory and converts between view and map coordinates.
 * It does not depend on a window system: the Win32 and the Dear ImGui editors share it.
 */
class MapScene {
public:
    virtual ~MapScene() = default;

    virtual void setMission(rs_knl::Mission *pMission, int missionId);
    rs_knl::Mission* mission() const { return pMission_; }

    //! Sets the size of the view, in pixels
    void setViewSize(int width, int height) { viewWidth_ = width; viewHeight_ = height; }
    int viewWidth() const { return viewWidth_; }
    int viewHeight() const { return viewHeight_; }

    //! Draws the view. The buffer must hold viewWidth() * viewHeight() pixels, in 0xAARRGGBB format.
    void render(uint32_t *pixels);
    //! First part of render(): everything that does not depend on the tile under the mouse
    void renderMap(uint32_t *pixels);
    //! Second part: the entities that the map hides. If the mission changed, call renderMap() again first.
    void renderObscuredEntities(uint32_t *pixels);
    //! Draws a box around the selected entity
    void renderSelectedEntityBox(uint32_t *pixels);

    int activeZ() const { return activeZ_; }
    virtual void setActiveZ(int z);

    int explicitSelectedZ() const { return explicitSelectedZ_; }
    bool isAutoLayerSwitchingEnabled() const { return autoLayerSwitchingEnabled_; }
    void setAutoLayerSwitchingEnabled(bool enable) {
        autoLayerSwitchingEnabled_ = enable;
        if (enable) manualLayerOverride_ = false;
        viewChanged();
    }
    void toggleAutoLayerSwitching() {
        setAutoLayerSwitchingEnabled(!autoLayerSwitchingEnabled_);
    }
    bool isManualLayerOverride() const { return manualLayerOverride_; }
    void setManualLayerOverride(bool manual) { manualLayerOverride_ = manual; viewChanged(); }

    bool isSliceView() const { return isolateActiveZ_; }
    void setSliceView(bool isolate) { isolateActiveZ_ = isolate; viewChanged(); }

    // View filters
    bool isFilterBuildings() const { return filterBuildings_; }
    void setFilterBuildings(bool f) { filterBuildings_ = f; viewChanged(); }

    bool isFilterVehicles() const { return filterVehicles_; }
    void setFilterVehicles(bool f) { filterVehicles_ = f; viewChanged(); }

    bool isFilterCivilians() const { return filterCivilians_; }
    void setFilterCivilians(bool f) { filterCivilians_ = f; viewChanged(); }

    bool isFilterPolice() const { return filterPolice_; }
    void setFilterPolice(bool f) { filterPolice_ = f; viewChanged(); }

    bool isFilterGuards() const { return filterGuards_; }
    void setFilterGuards(bool f) { filterGuards_ = f; viewChanged(); }

    bool isFilterCriminals() const { return filterCriminals_; }
    void setFilterCriminals(bool f) { filterCriminals_ = f; viewChanged(); }

    bool isFilterAgents() const { return filterAgents_; }
    void setFilterAgents(bool f) { filterAgents_ = f; viewChanged(); }

    bool isFilterWeapons() const { return filterWeapons_; }
    void setFilterWeapons(bool f) { filterWeapons_ = f; viewChanged(); }

    void selectAllFilters(bool enable) {
        filterBuildings_ = enable;
        filterVehicles_ = enable;
        filterCivilians_ = enable;
        filterPolice_ = enable;
        filterGuards_ = enable;
        filterCriminals_ = enable;
        filterAgents_ = enable;
        filterWeapons_ = enable;
        viewChanged();
    }

    bool isPedVisible(const rs_knl::PedInstance *p) const;
    bool isBuildingOrStructureTile(rs_knl::Map *pMap, int tx, int ty, int tz, uint8_t tileId) const;

    float zoom() const { return zoom_; }
    virtual void setZoom(float z);
    void zoomIn() { setZoom(zoom_ + 0.25f); }
    void zoomOut() { setZoom(zoom_ - 0.25f); }
    //! Zooms one step in or out, and keeps the given point of the view in place
    void zoomAt(bool closer, int x, int y);

    //! Moves the top left corner of the view. The coordinates do not depend on the zoom.
    void setCamera(int x, int y);
    Point2D camera() const { return { cameraX_, cameraY_ }; }
    void centerOnSquadSpawn();
    void centerOnTile(const rs_knl::TilePoint &targetPt);
    void centerOnEntity(rs_knl::ShootableMapObject *pObj) { if (pObj) centerOnTile(pObj->position()); }

    rs_knl::ShootableMapObject* selectedEntity() const { return targetSelected_; }
    bool hasSelectedEntity() const { return targetSelected_ != nullptr; }
    virtual void setSelectedEntity(rs_knl::ShootableMapObject *pObj) { targetSelected_ = pObj; viewChanged(); }

    // Conversions between the view and the map
    rs_knl::TilePoint screenToMapPoint(int sx, int sy) const;
    rs_knl::TilePoint screenToMapPointAtZ(int sx, int sy, int targetZ) const;
    Point2D mapPointToScreen(const rs_knl::TilePoint &tp) const;
    Point2D entityPointToScreen(const rs_knl::TilePoint &tp) const;
    rs_knl::ShootableMapObject* hitTestEntityAtScreen(int sx, int sy) const;
    std::vector<rs_knl::ShootableMapObject*> hitTestAllEntitiesAtScreen(int sx, int sy) const;
    rs_knl::TilePoint pickTileAtScreen(int sx, int sy) const;
    bool findTileAtScreen(int sx, int sy, rs_knl::TilePoint *outTile = nullptr) const;

    static rs_knl::Vehicle* findAssignedVehicleForPed(rs_knl::Mission *pMission, rs_knl::PedInstance *p);

protected:
    //! Called when the view must be drawn again
    virtual void viewChanged() {}
    //! A character that is dragged does not follow its vehicle
    virtual bool isDragged(const rs_knl::PedInstance * /*p*/) const { return false; }

    void drawDiamondOutline(uint32_t *buf, int bw, int bh, int sx, int sy, uint32_t color);
    void drawDiamondOutlineAlpha(uint32_t *buf, int bw, int bh, int sx, int sy, uint32_t color, uint8_t alpha);
    void drawSmallDashedDiamond(uint32_t *buf, int bw, int bh, int sx, int sy, uint32_t color);
    void draw3DBoundingBox(uint32_t *buf, int bw, int bh, const rs_knl::TilePoint &pos, int heightPx, uint32_t wireColor, bool extendsUpward = true);

    int getHighestRoofZ(int tx, int ty, int tz) const;
    bool isEntityForegroundObscured(const rs_knl::MapObject *obj, int drawTx, int drawTy, int drawZ) const;
    rs_knl::Vehicle* findAssignedVehicleForPed(rs_knl::PedInstance *p) const;

    struct ObscuredOverlayItem {
        const rs_knl::MapObject *obj = nullptr;
        int groundAnchorX = 0;
        int groundAnchorY = 0;
        int roofAnchorX = 0;
        int roofAnchorY = 0;
        int groundZ = 0;
        int roofZ = 0;
        uint32_t outlineCol = 0;
        bool isSelected = false;
        bool isHovered = false;
        bool isVehicle = false;
        int squadSpawnIdx = -1;
    };

    //! Filled by renderMap(). The objects may not exist any more once the mission changes.
    std::vector<ObscuredOverlayItem> obscuredOverlays_;

    rs_knl::Mission *pMission_ = nullptr;
    int missionId_ = 1;
    int viewWidth_ = 0;
    int viewHeight_ = 0;

    // Camera & Zoom
    int cameraX_ = 0;
    int cameraY_ = 0;
    float zoom_ = 1.0f;
    int activeZ_ = 0;
    int explicitSelectedZ_ = 0;
    bool autoLayerSwitchingEnabled_ = true;
    bool manualLayerOverride_ = false;
    bool isolateActiveZ_ = false;

    // Filters
    bool filterBuildings_ = true;
    bool filterVehicles_ = true;
    bool filterCivilians_ = true;
    bool filterPolice_ = true;
    bool filterGuards_ = true;
    bool filterCriminals_ = true;
    bool filterAgents_ = true;
    bool filterWeapons_ = true;

    // Hover & Selection
    rs_knl::TilePoint currentTilePos_;
    rs_knl::ShootableMapObject *targetSelected_ = nullptr;
};

} // namespace rs_win_editor

#endif // EDITOR_MAP_SCENE_H_
