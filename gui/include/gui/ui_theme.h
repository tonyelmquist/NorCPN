/**************************************************************************
 *   Copyright (C) 2026 by the OpenCPN development team                    *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, see <https://www.gnu.org/licenses/>. *
 **************************************************************************/

/**
 * \file
 *
 * Semantic UI colour tokens. Instead of hardcoding wxColour values or using
 * the cryptic S52-style table names (DILG0, UINFR...), UI code asks for a
 * role -- Surface, Text, Accent, Danger -- and gets the right colour for the
 * current day / dusk / night scheme. Values live in the user colour tables
 * (user_colors.cpp) under the UI*** names, so they switch with the scheme.
 *
 * Night values are red-shifted and very dark to preserve night vision.
 */

#ifndef UI_THEME_H_
#define UI_THEME_H_

#include <wx/colour.h>
#include <wx/window.h>

#include "color_types.h"

namespace ui_theme {

enum class Color {
  Surface,        ///< Dialog and panel background
  SurfaceRaised,  ///< Cards, overlays, list and input backgrounds
  Text,           ///< Primary text
  TextMuted,      ///< Secondary text, descriptions, disabled items
  Border,         ///< Dividers and outlines
  Accent,         ///< Selected / active / primary action
  OnAccent,       ///< Text and icons drawn on Accent
  Danger,         ///< Alarms, MOB, destructive actions
  Warning,        ///< Cautions
  Safe,           ///< OK / connected / safe states (not "Success": an X11 macro)
  Highlight,      ///< Search-match and attention highlight background
  Selection,      ///< Subtle selected-row background

  // Overlay "chrome": everything drawn over the chart (toolbar, zoom and
  // scale bar, compass, chart bar, navigation console). Dark in every
  // scheme so existing light icons stay legible; red-shifted at night.
  Chrome,        ///< Overlay background
  ChromeText,    ///< Overlay primary text (instrument values)
  ChromeMuted,   ///< Overlay labels and secondary text
  ChromeActive,  ///< Toggled / active tool background
  ChromeBorder   ///< Overlay outlines
};

/** Colour for \a role in the current colour scheme. */
wxColour Get(Color role);

/** True in dusk and night schemes. */
bool IsDark();

/** True in the night schemes, where only dim red light is acceptable. */
bool IsNight();

/**
 * Tell the platform toolkit about the scheme: on GTK this selects the
 * theme's dark variant in dusk and night, so native widgets (entries,
 * scrollbars, buttons) stop glowing white on a dark-adapted bridge.
 */
void ApplyPlatformScheme(ColorScheme cs);

/**
 * Colour \a root and its children from the tokens: backgrounds, text and
 * input fields. For windows built by NorCPN UI code; legacy dialogs keep
 * using DimeControl(), which is itself driven by the same tokens.
 */
void Apply(wxWindow* root);

/**
 * At night, map any colour to the night red, keeping its relative
 * brightness, so user-chosen route/track colours do not glow green or blue
 * on a dark-adapted bridge. Unchanged in other schemes.
 */
wxColour NightTint(const wxColour& c);

/** Touch-friendly layout is on (Settings › User Interface). */
bool IsTouch();

/** Minimum touch target in pixels: ~10 mm when touch, ~7 mm otherwise. */
int TouchTarget();

/** Scale for text and spacing in NorCPN panels: 1.0, or ~1.2 for touch. */
double TouchScale();

/**
 * Best-effort touchscreen detection (Linux: an input device that looks like
 * a touchscreen, e.g. the Raspberry Pi display). Used on first start.
 */
bool DetectTouchscreen();

}  // namespace ui_theme

#endif  // UI_THEME_H_
