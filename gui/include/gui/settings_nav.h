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
 * The Options dialog sidebar: a "Settings" title, one row per top-level
 * page with an icon, the tabs of the open page as indented anchors, and a
 * footer (the "Show advanced settings" switch). It drives the book whose
 * own page list is hidden.
 */

#ifndef SETTINGS_NAV_H_
#define SETTINGS_NAV_H_

#include <map>
#include <vector>

#include <wx/bookctrl.h>
#include <wx/panel.h>

class wxStaticText;
class SettingsNavList;
class SettingsSearchBar;

class SettingsSidebar : public wxPanel {
public:
  SettingsSidebar(wxWindow* parent, wxBookCtrlBase* book);

  /** Icon for a top-level page: an SVG name in uidata/MUI_flat. */
  void SetIcon(int top, const wxString& svg);
  /** Icon for top-level pages without their own (plugin pages). */
  void SetDefaultIcon(const wxString& svg) { m_defaultIcon = svg; }

  /** Put w under a rule at the bottom. Create w with this as parent. */
  void SetFooter(wxWindow* w);

  /** Searching hides the book; picking a page must cancel the search. */
  void SetSearchBar(SettingsSearchBar* bar) { m_search = bar; }

  /** Re-read pages and tabs from the book; repaints only on change. */
  void Sync();

  /** Colours for the current scheme. */
  void ApplyTheme();

private:
  friend class SettingsNavList;
  struct Row {
    int top;
    int sub;  ///< Tab index in the page's notebook, or -1 for the page row
    wxString label;
    bool operator==(const Row& o) const {
      return top == o.top && sub == o.sub && label == o.label;
    }
  };

  void Activate(const Row& row);
  wxString IconFor(int top) const;

  wxBookCtrlBase* m_book;
  SettingsSearchBar* m_search = nullptr;
  wxStaticText* m_title;
  SettingsNavList* m_list;
  wxWindow* m_rule = nullptr;
  std::vector<Row> m_rows;
  int m_currentTop = -1;
  int m_currentSub = -1;
  std::map<int, wxString> m_icons;
  wxString m_defaultIcon;
};

#endif  // SETTINGS_NAV_H_
