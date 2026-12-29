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

#include "map_scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

#include "sprite_rasterizer.h"
#include "tile_rasterizer.h"
#include "rs-engine/gfx/tile.h"
#include "rs-kernel/mgr/missionmanager.h"
#include "rs-kernel/model/ped.h"
#include "rs-kernel/model/static.h"
#include "rs-kernel/model/vehicle.h"
#include "rs-kernel/model/weapon.h"

namespace rs_win_editor {

void MapScene::setMission(rs_knl::Mission *pMission, int missionId) {
    pMission_ = pMission;
    missionId_ = missionId;
    // They belong to the previous mission
    obscuredOverlays_.clear();
    activeZ_ = 0;
    explicitSelectedZ_ = 0;
    manualLayerOverride_ = false;
    isolateActiveZ_ = false;
    selectAllFilters(true);

    if (pMission_ && pMission_->map() && pMission_->map()->getTileManager()) {
        int palId = rs_knl::MissionManager::getMissionPaletteId(missionId);
        TileRasterizer::instance().setPalette(palId);
    }

    centerOnSquadSpawn();
    viewChanged();
}

void MapScene::centerOnTile(const rs_knl::TilePoint &targetPt) {
    if (!pMission_ || !pMission_->map()) {
        return;
    }
    rs_knl::Map *pMap = pMission_->map();
    activeZ_ = targetPt.tz;
    Point2D pt;
    pMap->tileToScreenPoint(targetPt, &pt);

    int viewW = static_cast<int>(viewWidth_ / zoom_);
    int viewH = static_cast<int>(viewHeight_ / zoom_);
    cameraX_ = pt.x - viewW / 2;
    cameraY_ = pt.y - viewH / 2;

    if (cameraX_ < 0) cameraX_ = 0;
    if (cameraY_ < 0) cameraY_ = 0;
    viewChanged();
}

void MapScene::centerOnSquadSpawn() {
    if (!pMission_ || !pMission_->map()) {
        return;
    }

    rs_knl::Map *pMap = pMission_->map();
    rs_knl::PedInstance *pSquadPed = nullptr;
    for (size_t i = 0; i < pMission_->numPeds(); ++i) {
        auto *p = pMission_->ped(i);
        if (p && p->isOurAgent()) {
            pSquadPed = p;
            break;
        }
    }

    rs_knl::TilePoint targetPt(-1, -1, 0);
    if (pSquadPed) {
        targetPt = rs_knl::TilePoint(pSquadPed->tileX(), pSquadPed->tileY(), pSquadPed->tileZ(), 0, 0);
    } else {
        targetPt = rs_knl::TilePoint(pMap->maxTx() / 2, pMap->maxTy() / 2, 0, 0, 0);
    }

    centerOnTile(targetPt);
}

void MapScene::setCamera(int x, int y) {
    cameraX_ = std::max(x, 0);
    cameraY_ = std::max(y, 0);
    viewChanged();
}

void MapScene::setZoom(float z) {
    if (z < 0.25f) z = 0.25f;
    if (z > 3.0f) z = 3.0f;
    zoom_ = z;
    viewChanged();
}

void MapScene::zoomAt(bool closer, int x, int y) {
    float oldZoom = zoom_;
    float newZoom = closer ? (oldZoom + 0.25f) : (oldZoom - 0.25f);
    if (newZoom < 0.25f) newZoom = 0.25f;
    if (newZoom > 3.0f) newZoom = 3.0f;

    if (std::abs(newZoom - oldZoom) > 0.01f) {
        // Center zoom on mouse cursor
        int worldX = static_cast<int>(x / oldZoom) + cameraX_;
        int worldY = static_cast<int>(y / oldZoom) + cameraY_;

        zoom_ = newZoom;
        cameraX_ = worldX - static_cast<int>(x / newZoom);
        cameraY_ = worldY - static_cast<int>(y / newZoom);

        if (cameraX_ < 0) cameraX_ = 0;
        if (cameraY_ < 0) cameraY_ = 0;

        viewChanged();
    }
}

void MapScene::setActiveZ(int z) {
    if (pMission_ && pMission_->map()) {
        if (z < 0) z = 0;
        if (z >= pMission_->map()->maxTz()) z = pMission_->map()->maxTz() - 1;
    }
    activeZ_ = z;
    explicitSelectedZ_ = z;
    manualLayerOverride_ = true;
    viewChanged();
}

bool MapScene::isPedVisible(const rs_knl::PedInstance *p) const {
    if (!p) return false;
    auto *ped = const_cast<rs_knl::PedInstance*>(p);
    switch (ped->type()) {
        case rs_knl::PedInstance::kPedTypeCivilian: return filterCivilians_;
        case rs_knl::PedInstance::kPedTypePolice:   return filterPolice_;
        case rs_knl::PedInstance::kPedTypeGuard:    return filterGuards_;
        case rs_knl::PedInstance::kPedTypeCriminal: return filterCriminals_;
        case rs_knl::PedInstance::kPedTypeAgent:    return filterAgents_;
        default: return true;
    }
}

bool MapScene::isBuildingOrStructureTile(rs_knl::Map *pMap, int tx, int ty, int tz, uint8_t tileId) const {
    if (tileId <= 4) return false;

    // 1. All walls, roofs, ramps/stairs, and handrails/windows/railings
    // 0x0A = Wall, 0x0D = Roof, 0x01..0x04 = Slope (Stairs), 0x0C = Handrail
    uint8_t type = TileRasterizer::instance().getTile(tileId).type;
    if (type == 0x0A || type == 0x0D || (type >= 0x01 && type <= 0x04) || type == 0x0C) {
        return true;
    }

    // 2. Specific known flat roof & catwalk structural tiles
    // In Syndicate, flat rooftops and catwalk platforms are made walkable with type 0x05 (Ground).
    static const std::array<bool, 256> kIsRoofGroundTile = []() {
        std::array<bool, 256> arr{};
        for (int id : { 91, 92, 94, 95, 97, 98, 99,
                        180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193,
                        210, 212, 215, 216, 217, 222, 223, 224, 230, 231, 232, 233, 234, 249, 250 }) {
            arr[id] = true;
        }
        return arr;
    }();
    if (kIsRoofGroundTile[tileId]) {
        return true;
    }

    // 3. Elevated structures: Any tile in a column that sits above the column's base terrain tile
    // (e.g. elevated platforms, bridges, towers, yellow hazard platforms, catwalks).
    if (pMap && tz > 0) {
        for (int zi = 0; zi < tz; ++zi) {
            rs_eng::Tile *lowerTile = pMap->getTileAt(tx, ty, zi);
            if (lowerTile && lowerTile->id() > 4) {
                uint8_t lowerId = static_cast<uint8_t>(lowerTile->id());
                uint8_t lowerType = TileRasterizer::instance().getTile(lowerId).type;
                bool lowerIsStructure = (lowerType == 0x0A || lowerType == 0x0D ||
                                         (lowerType >= 0x01 && lowerType <= 0x04) ||
                                         lowerType == 0x0C || kIsRoofGroundTile[lowerId]);
                if (!lowerIsStructure) {
                    // There is a base terrain tile below this layer in this column!
                    return true;
                }
            }
        }
    }

    return false;
}

void MapScene::render(uint32_t *pixels) {
    renderMap(pixels);
    renderObscuredEntities(pixels);
}

void MapScene::renderMap(uint32_t *pixels) {
    obscuredOverlays_.clear();
    // Fill background with dark cyberpunk grid color (#141914)
    std::fill(pixels, pixels + viewWidth_ * viewHeight_, 0xFF141914);

    if (!pMission_ || !pMission_->map()) {
        return;
    }

    rs_knl::Map *pMap = pMission_->map();
    int maxTx = pMap->maxTx();
    int maxTy = pMap->maxTy();
    int maxTz = pMap->maxTz();

    int viewW = static_cast<int>(viewWidth_ / zoom_);
    int viewH = static_cast<int>(viewHeight_ / zoom_);

    int buffer = 256;
    int minScreenX = cameraX_ - buffer;
    int maxScreenX = cameraX_ + viewW + buffer;
    int minScreenY = cameraY_ - buffer;
    int maxScreenY = cameraY_ + viewH + buffer;

    struct ViewportEntityItem {
        const rs_knl::MapObject *obj = nullptr;
        int anchorX = 0;
        int anchorY = 0;
        uint8_t alpha = 255;
        uint32_t outlineCol = 0;
        bool isStatic = false;
        bool isWallMounted = false;
        bool isObscured = false;
        bool drawn = false;
    };

    auto makeTileKey = [](int tx, int ty, int tz) -> uint32_t {
        return (static_cast<uint32_t>(tx & 0xFF) << 16) |
               (static_cast<uint32_t>(ty & 0xFF) << 8) |
               static_cast<uint32_t>(tz & 0xFF);
    };

    std::unordered_map<uint32_t, std::vector<ViewportEntityItem>> entityBuckets;
    int margin = static_cast<int>(128 * zoom_);

    auto checkAndQueueObscured = [&](const rs_knl::MapObject *obj, int drawTx, int drawTy, int drawZ,
                                     int ax, int ay, uint32_t col, bool isSel, bool isVeh) -> bool {
        if (!filterBuildings_) return false;
        int roofZ = getHighestRoofZ(drawTx, drawTy, drawZ);
        bool underRoof = (roofZ > drawZ);
        bool fgObscured = !underRoof && isEntityForegroundObscured(obj, drawTx, drawTy, drawZ);
        if (!underRoof && !fgObscured) return false;

        int roofAx = ax;
        int roofAy = ay - static_cast<int>(26 * zoom_);
        if (underRoof) {
            rs_knl::TilePoint roofTp(drawTx, drawTy, roofZ);
            Point2D roofPt = mapPointToScreen(roofTp);
            roofAx = roofPt.x;
            roofAy = roofPt.y;
        }
        obscuredOverlays_.push_back({ obj, ax, ay, roofAx, roofAy, drawZ, roofZ, col, isSel, false, isVeh, -1 });
        return true;
    };

    if (pMission_) {
        // 1. Statics (doors, windows, trees, signs, etc.)
        if (filterBuildings_) {
            for (size_t i = 0; i < pMission_->numStatics(); ++i) {
                rs_knl::Static *s = pMission_->statics(i);
                if (!s) continue;
                if (isolateActiveZ_ && s->tileZ() > activeZ_) continue;

                Point2D pt = entityPointToScreen(s->position());
                int ax = pt.x;
                int ay = pt.y;
                if (ax < -margin || ax > viewWidth_ + margin || ay < -margin || ay > viewHeight_ + margin) continue;

                uint8_t a = 255;
                uint32_t col = 0xFF00E5FF;

                bool isWall = s->isWallMounted();
                uint32_t key = makeTileKey(s->tileX(), s->tileY(), s->tileZ());
                entityBuckets[key].push_back({ s, ax, ay, a, col, true, isWall, false, false });
            }
        }

        // 2. Vehicles
        if (filterVehicles_) {
            for (size_t i = 0; i < pMission_->numVehicles(); ++i) {
                rs_knl::Vehicle *v = pMission_->vehicle(i);
                if (!v) continue;
                if (isolateActiveZ_ && v->tileZ() > activeZ_) continue;

                Point2D pt = entityPointToScreen(v->position());
                int ax = pt.x;
                int ay = pt.y;
                if (ax < -margin || ax > viewWidth_ + margin || ay < -margin || ay > viewHeight_ + margin) continue;

                uint8_t a = 255;
                uint32_t col = 0xFFFFD030;

                int drawTx = v->tileX();
                int drawTy = v->tileY();
                int drawZ = v->tileZ();
                if (v->getType() == rs_knl::Vehicle::kVehicleTypeTrainHead ||
                    v->getType() == rs_knl::Vehicle::kVehicleTypeTrainBody) {
                    drawZ += 1;
                    int wx = v->tileX() * 256 + v->position().ox;
                    int wy = v->tileY() * 256 + v->position().oy;
                    drawTx = (wx + 128) / 256;
                    drawTy = (wy + 128) / 256;
                }
                bool isSel = (v == targetSelected_);
                bool obs = checkAndQueueObscured(v, drawTx, drawTy, drawZ, ax, ay, col, isSel, true);
                uint32_t key = makeTileKey(drawTx, drawTy, drawZ);
                entityBuckets[key].push_back({ v, ax, ay, a, col, false, false, obs, false });
            }
        }

        // 3. Peds
        for (size_t i = 0; i < pMission_->numPeds(); ++i) {
            rs_knl::PedInstance *p = pMission_->ped(i);
            if (!p) continue;
            if (!isPedVisible(p)) continue;
            if (isolateActiveZ_ && p->tileZ() > activeZ_) continue;

            // Check if ped is inside a vehicle or assigned as driver
            rs_knl::Vehicle *assignedVeh = findAssignedVehicleForPed(p);
            if (assignedVeh && !isDragged(p)) {
                p->setPosition(assignedVeh->position());
            }

            Point2D pt = entityPointToScreen(p->position());
            int ax = pt.x;
            int ay = pt.y;
            if (ax < -margin || ax > viewWidth_ + margin || ay < -margin || ay > viewHeight_ + margin) continue;

            bool isSel = (p == targetSelected_);
            uint8_t a = assignedVeh ? (isSel ? 210 : 140) : 255;
            uint32_t col = 0xFF80D0FF;
            if (p->type() == rs_knl::PedInstance::kPedTypeGuard) col = 0xFFC040C0;
            else if (p->type() == rs_knl::PedInstance::kPedTypePolice) col = 0xFF4060FF;
            else if (p->type() == rs_knl::PedInstance::kPedTypeAgent) col = p->isOurAgent() ? 0xFF00FF66 : 0xFFFF3030;
            else if (p->type() == rs_knl::PedInstance::kPedTypeCriminal) col = 0xFFFF8020;

            bool obs = checkAndQueueObscured(p, p->tileX(), p->tileY(), p->tileZ(), ax, ay, col, isSel, false);
            uint32_t key = makeTileKey(p->tileX(), p->tileY(), p->tileZ());
            entityBuckets[key].push_back({ p, ax, ay, a, col, false, false, obs, false });
        }

        // 4. Ground Weapons
        if (filterWeapons_) {
            for (size_t i = 0; i < pMission_->numWeaponsOnGround(); ++i) {
                rs_knl::WeaponInstance *w = pMission_->weaponOnGround(i);
                if (!w) continue;
                if (isolateActiveZ_ && w->tileZ() > activeZ_) continue;

                Point2D pt = entityPointToScreen(w->position());
                int ax = pt.x;
                int ay = pt.y;
                if (ax < -margin || ax > viewWidth_ + margin || ay < -margin || ay > viewHeight_ + margin) continue;

                uint8_t a = 255;
                uint32_t col = 0xFF50FF50; // Mint green for ground weapons

                bool isSel = (w == targetSelected_);
                bool obs = checkAndQueueObscured(w, w->tileX(), w->tileY(), w->tileZ(), ax, ay, col, isSel, false);
                uint32_t key = makeTileKey(w->tileX(), w->tileY(), w->tileZ());
                entityBuckets[key].push_back({ w, ax, ay, a, col, false, false, obs, false });
            }
        }

        // Sort items within each bucket: statics & ground weapons first, then dead peds, then vehicles, then alive peds, then depth on same tile
        for (auto &[k, bucket] : entityBuckets) {
            std::stable_sort(bucket.begin(), bucket.end(), [](const ViewportEntityItem &a, const ViewportEntityItem &b) {
                if (a.isStatic != b.isStatic) return a.isStatic > b.isStatic;
                bool aIsWpn = a.obj && a.obj->is(rs_knl::MapObject::kNatureWeapon);
                bool bIsWpn = b.obj && b.obj->is(rs_knl::MapObject::kNatureWeapon);
                if (aIsWpn != bIsWpn) return aIsWpn > bIsWpn;

                bool aIsDeadPed = a.obj && a.obj->is(rs_knl::MapObject::kNaturePed) && 
                    !static_cast<const rs_knl::PedInstance*>(a.obj)->isAlive();
                bool bIsDeadPed = b.obj && b.obj->is(rs_knl::MapObject::kNaturePed) && 
                    !static_cast<const rs_knl::PedInstance*>(b.obj)->isAlive();
                if (aIsDeadPed != bIsDeadPed) return aIsDeadPed > bIsDeadPed;

                bool aIsVeh = a.obj && a.obj->is(rs_knl::MapObject::kNatureVehicle);
                bool bIsVeh = b.obj && b.obj->is(rs_knl::MapObject::kNatureVehicle);
                if (aIsVeh != bIsVeh) return aIsVeh > bIsVeh;
                if (a.obj && b.obj) {
                    return const_cast<rs_knl::MapObject*>(a.obj)->isBehindObjectOnSameTile(const_cast<rs_knl::MapObject*>(b.obj));
                }
                return false;
            });
        }
    }

    auto drawEntitiesAt = [&](int tx, int ty, int tz, bool wallStaticsOnly) {
        if (isolateActiveZ_ && tz > activeZ_) return;
        uint32_t key = makeTileKey(tx, ty, tz);
        auto it = entityBuckets.find(key);
        if (it == entityBuckets.end()) return;
        for (auto &item : it->second) {
            if (item.drawn) continue;
            if (wallStaticsOnly && !item.isWallMounted) continue;
            drawDiamondOutline(pixels, viewWidth_, viewHeight_, item.anchorX, item.anchorY, item.outlineCol);
            SpriteRasterizer::instance().drawEntity(pixels, viewWidth_, viewHeight_, item.obj, item.anchorX, item.anchorY, zoom_, item.alpha);
            item.drawn = true;
        }
    };

    int sw = 0;
    int sh = 0;
    int chky = 0;
    int shm = maxTx + maxTy + maxTz * 2 + 8;
    int zr = shm + maxTz + 1;

    for (int inc = 0; inc < zr; ++inc) {
        int ye = sh + inc;
        // Scan ascending in s (elevation) within each isometric diagonal so lower floor tiles
        // (z < s) draw strictly before entities at prev_z = s, while same-level walls (z = s)
        // and overhead roofs (z > s) draw after them.
        for (int s = 0; s <= maxTz; ++s) {
            int obj_yb = ye - 2 - s;
            if (obj_yb >= 0 && obj_yb >= sh && obj_yb < shm) {
                int tile_y = obj_yb;
                for (int tile_x = sw; tile_y >= chky && tile_x < maxTx; ++tile_x) {
                    if (tile_x < 0 || tile_y >= maxTy) {
                        --tile_y;
                        continue;
                    }
                    int screen_w = (maxTx + (tile_x - tile_y)) * (rs_eng::Tile::kTileWidth / 2);
                    int coord_h = ((maxTz + tile_x + tile_y) - s) * (rs_eng::Tile::kTileHeight / 3);
                    if (screen_w + 64 >= minScreenX && screen_w <= maxScreenX &&
                        coord_h + 48 >= minScreenY && coord_h <= maxScreenY) {
                        if (!isolateActiveZ_ || s <= activeZ_) {
                            // If there is a non-wall-mounted entity (ped/car) on s,
                            // draw any wall statics (windows/signs) above it (dz = 1..3) first
                            bool hasNonWallObj = false;
                            uint32_t curKey = makeTileKey(tile_x, tile_y, s);
                            auto curIt = entityBuckets.find(curKey);
                            if (curIt != entityBuckets.end()) {
                                for (const auto &item : curIt->second) {
                                    if (!item.drawn && !item.isWallMounted) {
                                        hasNonWallObj = true;
                                        break;
                                    }
                                }
                            }
                            if (hasNonWallObj) {
                                for (int dz = 1; dz <= 3; ++dz) {
                                    drawEntitiesAt(tile_x, tile_y, s + dz, true);
                                }
                            }
                            drawEntitiesAt(tile_x, tile_y, s, false);
                        }
                    }
                    --tile_y;
                }
            }

            if (s < maxTz) {
                int tile_yb = ye - 1 - s;
                if (tile_yb >= 0 && tile_yb >= sh && tile_yb < shm) {
                    int tile_y = tile_yb;
                    for (int tile_x = sw; tile_y >= chky && tile_x < maxTx; ++tile_x) {
                        if (tile_x < 0 || tile_y >= maxTy) {
                            --tile_y;
                            continue;
                        }
                        int screen_w = (maxTx + (tile_x - tile_y)) * (rs_eng::Tile::kTileWidth / 2);
                        int coord_h = ((maxTz + tile_x + tile_y) - (s - 1)) * (rs_eng::Tile::kTileHeight / 3);
                        if (screen_w + 64 >= minScreenX && screen_w <= maxScreenX &&
                            coord_h + 48 >= minScreenY && coord_h <= maxScreenY) {
                            if (!isolateActiveZ_ || s <= activeZ_) {
                                rs_eng::Tile *t = pMap->getTileAt(tile_x, tile_y, s);
                                if (t && t->id() != 0) {
                                    bool skipTile = false;
                                    if (!filterBuildings_) {
                                        if (isBuildingOrStructureTile(pMap, tile_x, tile_y, s, static_cast<uint8_t>(t->id()))) {
                                            skipTile = true;
                                        }
                                    }
                                    if (!skipTile) {
                                        int drawX = static_cast<int>((screen_w - cameraX_) * zoom_);
                                        int drawY = static_cast<int>((coord_h - cameraY_) * zoom_);

                                        if (std::abs(zoom_ - 1.0f) < 0.01f) {
                                            TileRasterizer::instance().drawTile(pixels, viewWidth_, viewHeight_, static_cast<uint8_t>(t->id()), drawX, drawY);
                                        } else {
                                            TileRasterizer::instance().drawTileScaled(pixels, viewWidth_, viewHeight_, static_cast<uint8_t>(t->id()), drawX, drawY, zoom_);
                                        }
                                    }
                                }
                            }
                        }
                        --tile_y;
                    }
                }
            }
        }
    }

    // Render any remaining entities that were outside the tile bounds or on higher layers
    for (auto &[k, bucket] : entityBuckets) {
        for (auto &item : bucket) {
            if (!item.drawn) {
                if (isolateActiveZ_ && item.obj && item.obj->tileZ() > activeZ_) continue;
                drawDiamondOutline(pixels, viewWidth_, viewHeight_, item.anchorX, item.anchorY, item.outlineCol);
                SpriteRasterizer::instance().drawEntity(pixels, viewWidth_, viewHeight_, item.obj, item.anchorX, item.anchorY, zoom_, item.alpha);
                item.drawn = true;
            }
        }
    }
}

void MapScene::renderObscuredEntities(uint32_t *pixels) {
    // Option 1: Render Obscured Entities Overlay (Guideline, roof diamond, ground dashed footprint, X-ray ghost sprite)
    auto drawVerticalDashedLine = [&](uint32_t *buf, int bw, int bh, int x, int y1, int y2, uint32_t color) {
        if (x < 0 || x >= bw) return;
        int startY = std::max(0, std::min(y1, y2));
        int endY = std::min(bh - 1, std::max(y1, y2));
        for (int y = startY; y <= endY; ++y) {
            if ((y / 3) % 2 == 0) {
                buf[y * bw + x] = color;
            }
        }
    };

    for (auto &item : obscuredOverlays_) {
        item.isHovered = currentTilePos_.tx == item.obj->tileX() && currentTilePos_.ty == item.obj->tileY();
        // Obscured actors/vehicles marker (grid square) underneath them, consistent with visible actors but faded
        uint8_t markerAlpha = item.isSelected ? 220 : (item.isHovered ? 190 : 130);
        drawDiamondOutlineAlpha(pixels, viewWidth_, viewHeight_, item.groundAnchorX, item.groundAnchorY, item.outlineCol, markerAlpha);

        // Guidelines and roof diamonds are drawn for selected entities under an overhead roof
        if (item.isSelected && item.roofZ > item.groundZ) {
            uint32_t lineCol = 0xFFFFD700;

            // 1. Vertical dashed guideline connecting ground floor to roof surface
            drawVerticalDashedLine(pixels, viewWidth_, viewHeight_, item.groundAnchorX, item.roofAnchorY, item.groundAnchorY, lineCol);

            // 2. Small dashed diamond on roof surface
            drawSmallDashedDiamond(pixels, viewWidth_, viewHeight_, item.roofAnchorX, item.roofAnchorY, lineCol);
        }

        // 4. Semi-transparent X-ray ghost sprite through roof (rendered for ALL obscured entities)
        if (item.obj) {
            uint8_t ghostAlpha = item.isSelected ? 210 : (item.isHovered ? 180 : 130);
            SpriteRasterizer::instance().drawEntity(pixels, viewWidth_, viewHeight_, item.obj, item.groundAnchorX, item.groundAnchorY, zoom_, ghostAlpha);
        }
    }
}

void MapScene::renderSelectedEntityBox(uint32_t *pixels) {
    if (!targetSelected_) return;

    int heightPx = static_cast<int>(16 * zoom_);
    if (dynamic_cast<rs_knl::PedInstance*>(targetSelected_)) {
        heightPx = static_cast<int>(26 * zoom_);
    } else if (dynamic_cast<rs_knl::Vehicle*>(targetSelected_)) {
        heightPx = static_cast<int>(16 * zoom_);
    } else if (dynamic_cast<rs_knl::WeaponInstance*>(targetSelected_)) {
        heightPx = static_cast<int>(8 * zoom_);
    }
    draw3DBoundingBox(pixels, viewWidth_, viewHeight_, targetSelected_->position(), heightPx, 0xFFFFD700, true); // Gold
}

rs_knl::TilePoint MapScene::screenToMapPointAtZ(int sx, int sy, int targetZ) const {
    if (!pMission_ || !pMission_->map()) return rs_knl::TilePoint(0, 0, 0);

    int worldX = static_cast<int>(sx / zoom_) + cameraX_;
    int worldY = static_cast<int>(sy / zoom_) + cameraY_;

    worldY += targetZ * (rs_eng::Tile::kTileHeight / 3);

    rs_knl::TilePoint tp = pMission_->map()->screenToTilePoint(worldX, worldY);
    tp.tz = targetZ;
    return tp;
}

rs_knl::TilePoint MapScene::screenToMapPoint(int sx, int sy) const {
    return screenToMapPointAtZ(sx, sy, activeZ_);
}

rs_knl::Vehicle* MapScene::findAssignedVehicleForPed(rs_knl::Mission *pMission, rs_knl::PedInstance *p) {
    if (!p || !pMission) return nullptr;
    if (p->inVehicle()) return p->inVehicle();
    for (size_t vIdx = 0; vIdx < pMission->numVehicles(); ++vIdx) {
        if (auto *v = pMission->vehicle(vIdx)) {
            if (v->getDriver() == p) return v;
        }
    }
    return nullptr;
}

rs_knl::Vehicle* MapScene::findAssignedVehicleForPed(rs_knl::PedInstance *p) const {
    return findAssignedVehicleForPed(pMission_, p);
}

std::vector<rs_knl::ShootableMapObject*> MapScene::hitTestAllEntitiesAtScreen(int sx, int sy) const {
    std::vector<rs_knl::ShootableMapObject*> results;
    if (!pMission_) return results;

    struct HitCandidate {
        rs_knl::ShootableMapObject *obj;
        int distSq;
        int priority; // 0 for squad, 1 for peds, 2 for vehicles, 3 for statics
    };
    std::vector<HitCandidate> candidates;
    // The slice view does not draw what is above the active layer
    auto isAboveSlice = [this](rs_knl::MapObject *obj) { return isolateActiveZ_ && obj->tileZ() > activeZ_; };
    const int maxDistSq = 48 * 48; // 48-pixel screen radius

    // 1. Check peds (skip in-vehicle drivers so only the vehicle is selectable)
    for (size_t i = 0; i < pMission_->numPeds(); ++i) {
        rs_knl::PedInstance *p = pMission_->ped(i);
        if (!p || !isPedVisible(p) || isAboveSlice(p)) continue;
        if (findAssignedVehicleForPed(p) != nullptr) continue;
        Point2D pt = entityPointToScreen(p->position());
        int dx = pt.x - sx;
        int dy = pt.y - sy;
        int dsq = dx * dx + dy * dy;

        int roofZ = getHighestRoofZ(p->tileX(), p->tileY(), p->tileZ());
        if (roofZ > p->tileZ()) {
            rs_knl::TilePoint roofTp(p->tileX(), p->tileY(), roofZ);
            Point2D rpt = mapPointToScreen(roofTp);
            int rdx = rpt.x - sx;
            int rdy = rpt.y - 12 - sy;
            int rdsq = rdx * rdx + rdy * rdy;
            if (rdsq < dsq) dsq = rdsq;
        }

        if (dsq < maxDistSq) {
            candidates.push_back({ p, dsq, (p->isOurAgent() ? 0 : 1) });
        }
    }

    // 3. Check vehicles
    if (filterVehicles_) {
        for (size_t i = 0; i < pMission_->numVehicles(); ++i) {
            rs_knl::Vehicle *v = pMission_->vehicle(i);
            if (!v || isAboveSlice(v)) continue;
            Point2D pt = entityPointToScreen(v->position());
            int dx = pt.x - sx;
            int dy = pt.y - sy;
            int dsq = dx * dx + dy * dy;

            int roofZ = getHighestRoofZ(v->tileX(), v->tileY(), v->tileZ());
            if (roofZ > v->tileZ()) {
                rs_knl::TilePoint roofTp(v->tileX(), v->tileY(), roofZ);
                Point2D rpt = mapPointToScreen(roofTp);
                int rdx = rpt.x - sx;
                int rdy = rpt.y - 12 - sy;
                int rdsq = rdx * rdx + rdy * rdy;
                if (rdsq < dsq) dsq = rdsq;
            }

            if (dsq < maxDistSq) {
                candidates.push_back({ v, dsq, 2 });
            }
        }
    }

    // 4. Check statics
    if (filterBuildings_) {
        for (size_t i = 0; i < pMission_->numStatics(); ++i) {
            rs_knl::Static *s = pMission_->statics(i);
            if (!s || isAboveSlice(s)) continue;
            Point2D pt = entityPointToScreen(s->position());
            int dx = pt.x - sx;
            int dy = pt.y - sy;
            int dsq = dx * dx + dy * dy;
            if (dsq < maxDistSq) {
                candidates.push_back({ s, dsq, 3 });
            }
        }
    }

    // 5. Check ground weapons
    if (filterWeapons_) {
        for (size_t i = 0; i < pMission_->numWeaponsOnGround(); ++i) {
            rs_knl::WeaponInstance *w = pMission_->weaponOnGround(i);
            if (!w || isAboveSlice(w)) continue;
            Point2D pt = entityPointToScreen(w->position());
            int dx = pt.x - sx;
            int dy = pt.y - sy;
            int dsq = dx * dx + dy * dy;

            int roofZ = getHighestRoofZ(w->tileX(), w->tileY(), w->tileZ());
            if (roofZ > w->tileZ()) {
                rs_knl::TilePoint roofTp(w->tileX(), w->tileY(), roofZ);
                Point2D rpt = mapPointToScreen(roofTp);
                int rdx = rpt.x - sx;
                int rdy = rpt.y - 12 - sy;
                int rdsq = rdx * rdx + rdy * rdy;
                if (rdsq < dsq) dsq = rdsq;
            }

            if (dsq < maxDistSq) {
                candidates.push_back({ w, dsq, 1 });
            }
        }
    }

    // Sort by distSq ascending, then priority
    std::stable_sort(candidates.begin(), candidates.end(), [](const HitCandidate &a, const HitCandidate &b) {
        if (a.distSq != b.distSq) return a.distSq < b.distSq;
        return a.priority < b.priority;
    });

    for (const auto &c : candidates) {
        if (std::find(results.begin(), results.end(), c.obj) == results.end()) {
            results.push_back(c.obj);
        }
    }

    // 5. Fallback to tile coordinate match if empty
    if (results.empty()) {
        rs_knl::TilePoint tp = screenToMapPoint(sx, sy);
        if (filterVehicles_) {
            for (size_t i = 0; i < pMission_->numVehicles(); ++i) {
                rs_knl::Vehicle *v = pMission_->vehicle(i);
                if (v && !isAboveSlice(v) && v->tileX() == tp.tx && v->tileY() == tp.ty) {
                    results.push_back(v);
                    break;
                }
            }
        }
        if (results.empty()) {
            for (size_t i = 0; i < pMission_->numPeds(); ++i) {
                rs_knl::PedInstance *p = pMission_->ped(i);
                if (p && isPedVisible(p) && !isAboveSlice(p) && p->tileX() == tp.tx && p->tileY() == tp.ty && findAssignedVehicleForPed(p) == nullptr) {
                    results.push_back(p);
                    break;
                }
            }
        }
        if (results.empty() && filterBuildings_) {
            for (size_t i = 0; i < pMission_->numStatics(); ++i) {
                rs_knl::Static *s = pMission_->statics(i);
                if (s && !isAboveSlice(s) && s->tileX() == tp.tx && s->tileY() == tp.ty) {
                    results.push_back(s);
                    break;
                }
            }
        }
        if (results.empty() && filterWeapons_) {
            for (size_t i = 0; i < pMission_->numWeaponsOnGround(); ++i) {
                rs_knl::WeaponInstance *w = pMission_->weaponOnGround(i);
                if (w && !isAboveSlice(w) && w->tileX() == tp.tx && w->tileY() == tp.ty) {
                    results.push_back(w);
                    break;
                }
            }
        }
    }

    return results;
}

rs_knl::ShootableMapObject* MapScene::hitTestEntityAtScreen(int sx, int sy) const {
    auto candidates = hitTestAllEntitiesAtScreen(sx, sy);
    return candidates.empty() ? nullptr : candidates[0];
}

bool MapScene::findTileAtScreen(int sx, int sy, rs_knl::TilePoint *outTile) const {
    if (!pMission_ || !pMission_->map()) return false;
    rs_knl::Map *pMap = pMission_->map();

    int worldX = static_cast<int>(sx / zoom_) + cameraX_;
    int worldY = static_cast<int>(sy / zoom_) + cameraY_;

    int topZ = isolateActiveZ_ ? activeZ_ : (pMap->maxTz() - 1);
    int bottomZ = isolateActiveZ_ ? activeZ_ : 0;
    int u_base = static_cast<int>(std::floor(static_cast<float>(worldX) / 32.0f)) - pMap->maxTx();

    for (int z = topZ; z >= bottomZ; --z) {
        int v_base = static_cast<int>(std::floor(static_cast<float>(worldY) / 16.0f)) - pMap->maxTz() + z - 1;

        // At each layer z, at most 3 candidate tiles overlap (worldX, worldY).
        // Iterate vOffset 0..2 (foreground to background order).
        for (int vOffset = 0; vOffset <= 2; ++vOffset) {
            int V = v_base - vOffset;
            for (int uOffset = 0; uOffset <= 1; ++uOffset) {
                int U = u_base - uOffset;
                if ((U & 1) == (V & 1)) {
                    int tx = (V + U) / 2;
                    int ty = (V - U) / 2;
                    if (tx >= 0 && tx < pMap->maxTx() && ty >= 0 && ty < pMap->maxTy()) {
                        rs_eng::Tile *t = pMap->getTileAt(tx, ty, z);
                        if (t && t->id() != 0) {
                            if (!filterBuildings_) {
                                if (isBuildingOrStructureTile(pMap, tx, ty, z, static_cast<uint8_t>(t->id()))) {
                                    continue;
                                }
                            }
                            int screen_w = (pMap->maxTx() + (tx - ty)) * (rs_eng::Tile::kTileWidth / 2);
                            int coord_h = ((pMap->maxTz() + tx + ty) - (z - 1)) * (rs_eng::Tile::kTileHeight / 3);
                            int localX = worldX - screen_w;
                            int localY = worldY - coord_h;
                            if (localX >= 0 && localX < 64 && localY >= 0 && localY < 48) {
                                const auto &winTile = TileRasterizer::instance().getTile(static_cast<uint8_t>(t->id()));
                                if (winTile.pixels[localY * 64 + localX] != 255) {
                                    if (outTile) {
                                        *outTile = rs_knl::TilePoint(tx, ty, z);
                                    }
                                    return true;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    return false;
}

rs_knl::TilePoint MapScene::pickTileAtScreen(int sx, int sy) const {
    rs_knl::TilePoint hitTile(0, 0, 0);
    if (findTileAtScreen(sx, sy, &hitTile)) {
        return hitTile;
    }
    return screenToMapPoint(sx, sy);
}

Point2D MapScene::mapPointToScreen(const rs_knl::TilePoint &tp) const {
    Point2D res = {0, 0};
    if (!pMission_ || !pMission_->map()) return res;

    Point2D p;
    pMission_->map()->tileToScreenPoint(tp, &p);

    int worldX = p.x;
    int worldY = p.y - tp.tz * (rs_eng::Tile::kTileHeight / 3);
    worldY -= (tp.oz * (rs_eng::Tile::kTileHeight / 3)) / 128;

    res.x = static_cast<int>((worldX - cameraX_) * zoom_);
    res.y = static_cast<int>((worldY - cameraY_) * zoom_);
    return res;
}

Point2D MapScene::entityPointToScreen(const rs_knl::TilePoint &tp) const {
    Point2D res = {0, 0};
    if (!pMission_ || !pMission_->map()) return res;

    Point2D p;
    pMission_->map()->tileToScreenPoint(tp, &p);

    int worldX = p.x;
    int worldY = p.y - tp.tz * (rs_eng::Tile::kTileHeight / 3) + (rs_eng::Tile::kTileHeight / 3);
    worldY -= (tp.oz * (rs_eng::Tile::kTileHeight / 3)) / 128;

    res.x = static_cast<int>((worldX - cameraX_) * zoom_);
    res.y = static_cast<int>((worldY - cameraY_) * zoom_);
    return res;
}

void MapScene::drawDiamondOutline(uint32_t *buf, int bw, int bh, int sx, int sy, uint32_t color) {
    int halfW = static_cast<int>(32 * zoom_);
    int halfH = static_cast<int>(16 * zoom_);

    Point2D pts[4] = {
        { sx, sy - halfH },
        { sx + halfW, sy },
        { sx, sy + halfH },
        { sx - halfW, sy }
    };

    auto plotLine = [&](Point2D p1, Point2D p2) {
        int dx = std::abs(p2.x - p1.x), sx = p1.x < p2.x ? 1 : -1;
        int dy = -std::abs(p2.y - p1.y), sy = p1.y < p2.y ? 1 : -1;
        int err = dx + dy, e2;
        int cx = p1.x, cy = p1.y;
        while (true) {
            if (cx >= 0 && cx < bw && cy >= 0 && cy < bh) {
                buf[cy * bw + cx] = color;
            }
            if (cx == p2.x && cy == p2.y) break;
            e2 = 2 * err;
            if (e2 >= dy) { err += dy; cx += sx; }
            if (e2 <= dx) { err += dx; cy += sy; }
        }
    };

    plotLine(pts[0], pts[1]);
    plotLine(pts[1], pts[2]);
    plotLine(pts[2], pts[3]);
    plotLine(pts[3], pts[0]);
}

void MapScene::drawDiamondOutlineAlpha(uint32_t *buf, int bw, int bh, int sx, int sy, uint32_t color, uint8_t alpha) {
    int halfW = static_cast<int>(32 * zoom_);
    int halfH = static_cast<int>(16 * zoom_);

    Point2D pts[4] = {
        { sx, sy - halfH },
        { sx + halfW, sy },
        { sx, sy + halfH },
        { sx - halfW, sy }
    };

    auto plotLineAlpha = [&](Point2D p1, Point2D p2) {
        int dx = std::abs(p2.x - p1.x), sxStep = p1.x < p2.x ? 1 : -1;
        int dy = -std::abs(p2.y - p1.y), syStep = p1.y < p2.y ? 1 : -1;
        int err = dx + dy, e2;
        int cx = p1.x, cy = p1.y;
        while (true) {
            if (cx >= 0 && cx < bw && cy >= 0 && cy < bh) {
                uint32_t bg = buf[cy * bw + cx];
                uint32_t rb = (color & 0x00FF00FF) * alpha + (bg & 0x00FF00FF) * (256 - alpha);
                uint32_t g  = (color & 0x0000FF00) * alpha + (bg & 0x0000FF00) * (256 - alpha);
                buf[cy * bw + cx] = 0xFF000000 | ((rb >> 8) & 0x00FF00FF) | ((g >> 8) & 0x0000FF00);
            }
            if (cx == p2.x && cy == p2.y) break;
            e2 = 2 * err;
            if (e2 >= dy) { err += dy; cx += sxStep; }
            if (e2 <= dx) { err += dx; cy += syStep; }
        }
    };

    plotLineAlpha(pts[0], pts[1]);
    plotLineAlpha(pts[1], pts[2]);
    plotLineAlpha(pts[2], pts[3]);
    plotLineAlpha(pts[3], pts[0]);
}

void MapScene::drawSmallDashedDiamond(uint32_t *buf, int bw, int bh, int sx, int sy, uint32_t color) {
    int halfW = std::max(6, static_cast<int>(16 * zoom_));
    int halfH = std::max(3, static_cast<int>(8 * zoom_));

    Point2D pts[4] = {
        { sx, sy - halfH },
        { sx + halfW, sy },
        { sx, sy + halfH },
        { sx - halfW, sy }
    };

    auto plotDashedLine = [&](Point2D p1, Point2D p2) {
        int dx = std::abs(p2.x - p1.x), sxStep = p1.x < p2.x ? 1 : -1;
        int dy = -std::abs(p2.y - p1.y), syStep = p1.y < p2.y ? 1 : -1;
        int err = dx + dy, e2;
        int cx = p1.x, cy = p1.y;
        int step = 0;
        while (true) {
            if ((step / 2) % 2 == 0) {
                if (cx >= 0 && cx < bw && cy >= 0 && cy < bh) {
                    buf[cy * bw + cx] = color;
                }
            }
            if (cx == p2.x && cy == p2.y) break;
            e2 = 2 * err;
            if (e2 >= dy) { err += dy; cx += sxStep; }
            if (e2 <= dx) { err += dx; cy += syStep; }
            ++step;
        }
    };

    plotDashedLine(pts[0], pts[1]);
    plotDashedLine(pts[1], pts[2]);
    plotDashedLine(pts[2], pts[3]);
    plotDashedLine(pts[3], pts[0]);
}

int MapScene::getHighestRoofZ(int tx, int ty, int tz) const {
    if (!pMission_ || !pMission_->map()) return -1;
    rs_knl::Map *pMap = pMission_->map();
    int maxZ = isolateActiveZ_ ? std::min(pMap->maxTz(), activeZ_ + 1) : pMap->maxTz();
    int highest = -1;
    for (int z = tz + 1; z < maxZ; ++z) {
        rs_eng::Tile *t = pMap->getTileAt(tx, ty, z);
        if (t && t->id() != 0 && t->notTransparent()) {
            highest = z;
        }
    }
    return highest;
}

bool MapScene::isEntityForegroundObscured(const rs_knl::MapObject *obj, int drawTx, int drawTy, int drawZ) const {
    if (!pMission_ || !pMission_->map() || !obj) return false;
    rs_knl::Map *pMap = pMission_->map();

    uint16_t animId = obj->getDrawAnimation();
    int frameId = obj->getDrawFrame();
    if (animId == 0) return false;

    int minX = 0, minY = 0, maxX = 0, maxY = 0;
    if (!SpriteRasterizer::instance().getAnimFrameBounds(animId, frameId, minX, minY, maxX, maxY)) {
        return false;
    }
    int bw = maxX - minX;
    int bh = maxY - minY;
    if (bw <= 0 || bh <= 0) return false;

    Point2D p;
    pMap->tileToScreenPoint(obj->position(), &p);
    int anchorWorldX = p.x;
    int anchorWorldY = p.y - obj->tileZ() * (rs_eng::Tile::kTileHeight / 3)
                     - (obj->position().oz * (rs_eng::Tile::kTileHeight / 3)) / 128
                     + (rs_eng::Tile::kTileHeight / 3);

    int boxL = anchorWorldX + minX;
    int boxT = anchorWorldY + minY;
    int boxR = anchorWorldX + maxX;
    int boxB = anchorWorldY + maxY;

    int stride = 1;
    while (((bw + stride - 1) / stride) * ((bh + stride - 1) / stride) > 1024) {
        ++stride;
    }
    int gridW = (bw + stride - 1) / stride;
    int gridH = (bh + stride - 1) / stride;
    int totalSamples = gridW * gridH;
    uint8_t covered[1024] = {};
    int coveredSamples = 0;

    const int maxTx = pMap->maxTx();
    const int maxTy = pMap->maxTy();
    const int mapMaxTz = pMap->maxTz();
    const int maxZ = isolateActiveZ_ ? std::min(mapMaxTz, activeZ_ + 1) : mapMaxTz;

    const int entSumXY = drawTx + drawTy;
    const int entSumXYZ = entSumXY + drawZ + 1;

    auto floorDiv = [](int a, int b) -> int {
        int q = a / b;
        int r = a % b;
        if (r != 0 && ((r < 0) != (b < 0))) --q;
        return q;
    };
    int uMin = floorDiv(boxL, rs_eng::Tile::kTileWidth / 2) - maxTx - 2;
    int uMax = floorDiv(boxR - 1, rs_eng::Tile::kTileWidth / 2) - maxTx;

    for (int tz = 0; tz < maxZ; ++tz) {
        int sMin = floorDiv(boxT, rs_eng::Tile::kTileHeight / 3) - mapMaxTz - 4 + tz;
        int sMax = floorDiv(boxB - 1, rs_eng::Tile::kTileHeight / 3) - mapMaxTz - 1 + tz;

        for (int s = sMin; s <= sMax; ++s) {
            const int sumXYZ = s + tz;
            if (sumXYZ < entSumXYZ) continue;

            for (int u = uMin; u <= uMax; ++u) {
                if (((s + u) & 1) != 0) continue;
                int tx = (s + u) >> 1;
                int ty = (s - u) >> 1;
                if (tx < 0 || tx >= maxTx || ty < 0 || ty >= maxTy) continue;

                if (sumXYZ == entSumXYZ) {
                    if (s < entSumXY) continue;
                    if (s == entSumXY && !(tx > drawTx || (tx == drawTx && ty == drawTy && tz == drawZ + 1))) continue;
                }

                rs_eng::Tile *t = pMap->getTileAt(tx, ty, tz);
                if (!t || t->id() == 0 || !t->notTransparent()) continue;
                if (!filterBuildings_ && isBuildingOrStructureTile(pMap, tx, ty, tz, static_cast<uint8_t>(t->id()))) {
                    continue;
                }

                const auto &wTile = TileRasterizer::instance().getTile(static_cast<uint8_t>(t->id()));
                if (!wTile.notAlpha) continue;

                int tileL = (maxTx + u) * (rs_eng::Tile::kTileWidth / 2);
                int tileT = ((mapMaxTz + s) - (tz - 1)) * (rs_eng::Tile::kTileHeight / 3);
                if (tileL >= boxR || tileL + rs_eng::Tile::kTileWidth <= boxL ||
                    tileT >= boxB || tileT + rs_eng::Tile::kTileHeight <= boxT) {
                    continue;
                }

                for (int gy = 0; gy < gridH; ++gy) {
                    int wy = boxT + gy * stride;
                    int ry = wy - tileT;
                    if (ry < 0 || ry >= rs_eng::Tile::kTileHeight) continue;
                    const uint8_t *tRow = &wTile.pixels[ry * rs_eng::Tile::kTileWidth];
                    for (int gx = 0; gx < gridW; ++gx) {
                        int idx = gy * gridW + gx;
                        if (covered[idx]) continue;
                        int wx = boxL + gx * stride;
                        int rx = wx - tileL;
                        if (rx < 0 || rx >= rs_eng::Tile::kTileWidth) continue;
                        if (tRow[rx] != 255) {
                            covered[idx] = 1;
                            ++coveredSamples;
                            if (coveredSamples * 2 >= totalSamples) {
                                return true;
                            }
                        }
                    }
                }
            }
        }
    }
    return false;
}

void MapScene::draw3DBoundingBox(uint32_t *buf, int bw, int bh, const rs_knl::TilePoint &pos, int heightPx, uint32_t wireColor, bool extendsUpward) {
    Point2D pt = extendsUpward ? entityPointToScreen(pos) : mapPointToScreen(pos);
    int halfW = static_cast<int>(32 * zoom_);
    int halfH = static_cast<int>(16 * zoom_);

    Point2D bBack, bRight, bFront, bLeft;
    Point2D tBack, tRight, tFront, tLeft;

    if (extendsUpward) {
        // Entity: pt is at foot/base, box extends upwards (-heightPx)
        bBack  = { pt.x, pt.y - halfH };
        bRight = { pt.x + halfW, pt.y };
        bFront = { pt.x, pt.y + halfH };
        bLeft  = { pt.x - halfW, pt.y };

        tBack  = { pt.x, pt.y - halfH - heightPx };
        tRight = { pt.x + halfW, pt.y - heightPx };
        tFront = { pt.x, pt.y + halfH - heightPx };
        tLeft  = { pt.x - halfW, pt.y - heightPx };
    } else {
        // Tile: pt is at top diamond center, box extends downwards (+heightPx)
        tBack  = { pt.x, pt.y - halfH };
        tRight = { pt.x + halfW, pt.y };
        tFront = { pt.x, pt.y + halfH };
        tLeft  = { pt.x - halfW, pt.y };

        bBack  = { pt.x, pt.y - halfH + heightPx };
        bRight = { pt.x + halfW, pt.y + heightPx };
        bFront = { pt.x, pt.y + halfH + heightPx };
        bLeft  = { pt.x - halfW, pt.y + heightPx };
    }

    auto plotLine = [&](Point2D p1, Point2D p2, uint32_t col) {
        int dx = std::abs(p2.x - p1.x), sx = p1.x < p2.x ? 1 : -1;
        int dy = -std::abs(p2.y - p1.y), sy = p1.y < p2.y ? 1 : -1;
        int err = dx + dy, e2;
        int cx = p1.x, cy = p1.y;
        while (true) {
            if (cx >= 0 && cx < bw && cy >= 0 && cy < bh) {
                buf[cy * bw + cx] = col;
            }
            if (cx == p2.x && cy == p2.y) break;
            e2 = 2 * err;
            if (e2 >= dy) { err += dy; cx += sx; }
            if (e2 <= dx) { err += dx; cy += sy; }
        }
    };

    auto plotDashedLine = [&](Point2D p1, Point2D p2, uint32_t col) {
        int dx = std::abs(p2.x - p1.x), sxStep = p1.x < p2.x ? 1 : -1;
        int dy = -std::abs(p2.y - p1.y), syStep = p1.y < p2.y ? 1 : -1;
        int err = dx + dy, e2;
        int cx = p1.x, cy = p1.y;
        int step = 0;
        while (true) {
            if ((step / 3) % 2 == 0) {
                if (cx >= 0 && cx < bw && cy >= 0 && cy < bh) {
                    buf[cy * bw + cx] = col;
                }
            }
            if (cx == p2.x && cy == p2.y) break;
            e2 = 2 * err;
            if (e2 >= dy) { err += dy; cx += sxStep; }
            if (e2 <= dx) { err += dx; cy += syStep; }
            ++step;
        }
    };

    // Draw bottom base diamond (front edges solid, rear edges dashed for depth)
    plotDashedLine(bBack, bRight, wireColor);
    plotDashedLine(bLeft, bBack, wireColor);
    plotLine(bLeft, bFront, wireColor);
    plotLine(bFront, bRight, wireColor);

    // Draw 4 vertical pillars
    plotDashedLine(bBack, tBack, wireColor);
    plotLine(bLeft, tLeft, wireColor);
    plotLine(bFront, tFront, wireColor);
    plotLine(bRight, tRight, wireColor);

    // Draw top diamond (all 4 edges solid)
    plotLine(tBack, tRight, wireColor);
    plotLine(tRight, tFront, wireColor);
    plotLine(tFront, tLeft, wireColor);
    plotLine(tLeft, tBack, wireColor);
}

} // namespace rs_win_editor
