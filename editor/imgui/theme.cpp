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

#include "theme.h"

#include "roboto_medium.h"

namespace rs_imgui_editor {

namespace {

constexpr float kFontSize = 16.0f;

constexpr ImVec4 color(unsigned rgb, float alpha = 1.0f) {
    return ImVec4(static_cast<float>(rgb >> 16 & 0xFF) / 255.0f, static_cast<float>(rgb >> 8 & 0xFF) / 255.0f,
                  static_cast<float>(rgb & 0xFF) / 255.0f, alpha);
}

constexpr ImVec4 kBackground = color(0x1B1E25);
constexpr ImVec4 kRaised = color(0x23272F);
constexpr ImVec4 kControl = color(0x2F343F);
constexpr ImVec4 kControlHovered = color(0x3B4250);
constexpr ImVec4 kControlActive = color(0x475063);
constexpr ImVec4 kLine = color(0x363C48);
constexpr ImVec4 kText = color(0xE4E7EC);
constexpr ImVec4 kMutedText = color(0x8E96A5);
constexpr ImVec4 kAccent = color(0x2F72E0);
constexpr ImVec4 kAccentHovered = color(0x4485F0);
constexpr ImVec4 kAccentActive = color(0x2461C6);
constexpr ImVec4 kTransparent = color(0x000000, 0.0f);

void setColors(ImVec4 (&colors)[ImGuiCol_COUNT]) {
    colors[ImGuiCol_Text] = kText;
    colors[ImGuiCol_TextDisabled] = kMutedText;
    colors[ImGuiCol_WindowBg] = kBackground;
    colors[ImGuiCol_ChildBg] = kTransparent;
    colors[ImGuiCol_PopupBg] = kRaised;
    colors[ImGuiCol_Border] = kLine;
    colors[ImGuiCol_FrameBg] = kControl;
    colors[ImGuiCol_FrameBgHovered] = kControlHovered;
    colors[ImGuiCol_FrameBgActive] = kControlActive;
    colors[ImGuiCol_TitleBg] = kRaised;
    colors[ImGuiCol_TitleBgActive] = kRaised;
    colors[ImGuiCol_TitleBgCollapsed] = kRaised;
    colors[ImGuiCol_MenuBarBg] = kBackground;
    colors[ImGuiCol_ScrollbarBg] = kTransparent;
    colors[ImGuiCol_ScrollbarGrab] = kControlHovered;
    colors[ImGuiCol_ScrollbarGrabHovered] = kControlActive;
    colors[ImGuiCol_ScrollbarGrabActive] = kAccent;
    colors[ImGuiCol_CheckMark] = kAccentHovered;
    colors[ImGuiCol_Button] = kControl;
    colors[ImGuiCol_ButtonHovered] = kControlHovered;
    colors[ImGuiCol_ButtonActive] = kControlActive;
    colors[ImGuiCol_Header] = color(0x2F72E0, 0.45f);
    colors[ImGuiCol_HeaderHovered] = kControlHovered;
    colors[ImGuiCol_HeaderActive] = kControlActive;
    colors[ImGuiCol_Separator] = kLine;
    colors[ImGuiCol_ResizeGrip] = kTransparent;
    colors[ImGuiCol_NavCursor] = kAccentHovered;
    colors[ImGuiCol_ModalWindowDimBg] = color(0x0B0D11, 0.60f);
}

void setSizes(ImGuiStyle &style) {
    style.FontSizeBase = kFontSize;
    style.WindowPadding = ImVec2(14.0f, 12.0f);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(8.0f, 7.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
    style.CellPadding = ImVec2(0.0f, 3.0f);
    style.WindowRounding = 8.0f;
    style.ChildRounding = 6.0f;
    style.PopupRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.GrabRounding = 6.0f;
    style.ImageRounding = 4.0f;
    style.MenuItemRounding = 4.0f;
    style.ScrollbarSize = 12.0f;
    style.FrameBorderSize = 0.0f;
}

void pushAccent() {
    ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentHovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, kAccentActive);
}

//! Draws an icon as high as the text at the given distance from the left side of the last button, or in its middle
void drawButtonIcon(Icon icon, float left = -1.0f) {
    const float size = ImGui::GetFontSize();
    const ImVec2 from = ImGui::GetItemRectMin();
    const ImVec2 area = ImGui::GetItemRectSize();
    const float x = left < 0.0f ? (area.x - size) / 2.0f : left;
    drawIcon(*ImGui::GetWindowDrawList(), icon, ImVec2(from.x + x, from.y + (area.y - size) / 2.0f), size,
             ImGui::GetColorU32(ImGuiCol_Text));
}

} // namespace

void applyTheme(float scale) {
    ImGuiStyle &style = ImGui::GetStyle();
    ImGui::StyleColorsDark(&style);
    setColors(style.Colors);
    setSizes(style);
    if (scale > 0.0f) {
        style.ScaleAllSizes(scale);
        style.FontScaleDpi = scale;
    }
    ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(roboto_medium_compressed_data, static_cast<int>(roboto_medium_compressed_size));
}

bool iconButton(const char *id, Icon icon, const char *tooltip, bool isActive) {
    if (isActive) {
        pushAccent();
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, kTransparent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kControlHovered);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, kControlActive);
    }
    ImGui::PushID(id);
    const float size = ImGui::GetFrameHeight();
    const bool isClicked = ImGui::Button("##icon", ImVec2(size, size));
    drawButtonIcon(icon);
    ImGui::SetItemTooltip("%s", tooltip);
    ImGui::PopID();
    ImGui::PopStyleColor(3);
    return isClicked;
}

bool primaryButton(const char *label) {
    pushAccent();
    const bool isClicked = ImGui::Button(label);
    ImGui::PopStyleColor(3);
    return isClicked;
}

float primaryButtonWidth(const char *label) {
    const ImGuiStyle &style = ImGui::GetStyle();
    return ImGui::CalcTextSize(label).x + ImGui::GetFontSize() + style.ItemInnerSpacing.x + 2.0f * style.FramePadding.x;
}

bool primaryButton(const char *label, Icon icon) {
    pushAccent();
    // The text is on the right, and the icon takes the place that is left
    ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(1.0f, 0.5f));
    const bool isClicked = ImGui::Button(label, ImVec2(primaryButtonWidth(label), 0.0f));
    ImGui::PopStyleVar();
    drawButtonIcon(icon, ImGui::GetStyle().FramePadding.x);
    ImGui::PopStyleColor(3);
    return isClicked;
}

void showHeading(const char *text) {
    ImGui::Spacing();
    ImGui::TextUnformatted(text);
    ImGui::Separator();
}

} // namespace rs_imgui_editor
