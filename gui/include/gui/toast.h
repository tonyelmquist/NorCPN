/***************************************************************************
 *   Copyright (C) 2026 NorCPN contributors                                *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 **************************************************************************/

/**
 * \file
 *
 * Toasts: small non-modal notices stacked at the top of the main window,
 * used instead of modal message boxes that only have an OK button. They do
 * not steal focus or block the chart. Info and warnings dismiss themselves;
 * errors stay until clicked.
 */

#ifndef TOAST_H_
#define TOAST_H_

#include <wx/string.h>

class wxWindow;

namespace toast {

enum class Level { kInfo, kWarning, kError };

/**
 * Show a toast. \a seconds <= 0 picks the default for the level
 * (info 6 s, warning 12 s, error: until dismissed).
 */
void Show(const wxString& title, const wxString& message,
          Level level = Level::kInfo, int seconds = 0);

/**
 * True when a message box with \a style, parented to \a parent, may be
 * shown as a toast: OK-only, and belonging to the visible main window
 * (not to another dialog, where the toast could end up hidden behind it).
 */
bool CanReplaceMessageBox(wxWindow* parent, long style);

/** Toast level for a message box style (wxICON_ERROR etc.). */
Level LevelForStyle(long style);

}  // namespace toast

#endif  // TOAST_H_
