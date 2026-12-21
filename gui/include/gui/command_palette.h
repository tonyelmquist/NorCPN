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
 * Command palette: a searchable list of every OpenCPN command, opened with
 * Ctrl-K (Cmd-K on macOS). Lets users find features that are otherwise only
 * reachable through single-letter hotkeys or context menus.
 */

#ifndef COMMAND_PALETTE_H_
#define COMMAND_PALETTE_H_

#include <functional>
#include <vector>

#include <wx/dialog.h>
#include <wx/string.h>

class wxTextCtrl;
class CommandListBox;

/** One entry in the palette. */
struct PaletteCommand {
  wxString label;     ///< What the user sees, e.g. "Show chart outlines"
  wxString category;  ///< Group shown in grey, e.g. "Charts"
  wxString shortcut;  ///< Hotkey hint, e.g. "O"; may be empty
  wxString keywords;  ///< Extra search terms, not displayed
  std::function<void()> run;
  /** A route, mark or track rather than a command: matched on its name
   * only, and only once something is typed. */
  bool place = false;
};

/**
 * Modal-less popup with a search field and a filtered command list.
 * Up/Down move the selection, Enter runs, Esc closes.
 */
class CommandPalette : public wxDialog {
public:
  /**
   * Show the palette centred near the top of \a parent. Commands are
   * dispatched as wxEVT_MENU events to \a target (normally the main frame).
   */
  static void Show(wxWindow* parent, wxWindow* target);

  /**
   * Score how well \a query matches \a text: 0 means no match, higher is
   * better. Word-start and contiguous matches score above scattered ones.
   */
  static int MatchScore(const wxString& query, const wxString& text);

private:
  CommandPalette(wxWindow* parent, std::vector<PaletteCommand> commands);

  void Filter();
  void RunSelected();
  void OnText(wxCommandEvent&);
  void OnCharHook(wxKeyEvent& ev);
  void OnActivate(wxActivateEvent& ev);

  std::vector<PaletteCommand> m_all;
  std::vector<const PaletteCommand*> m_shown;
  wxTextCtrl* m_search;
  CommandListBox* m_list;
  bool m_closing;
};

#endif  // COMMAND_PALETTE_H_
