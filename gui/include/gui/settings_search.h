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
 * Search across every page of the Options dialog. Indexes the visible text
 * of controls (labels, check boxes, radio buttons, group titles, tooltips)
 * on all top-level pages and sub-tabs, plugin pages included. Choosing a
 * result opens its page, scrolls to the control and highlights it.
 */

#ifndef SETTINGS_SEARCH_H_
#define SETTINGS_SEARCH_H_

#include <functional>
#include <vector>

#include <wx/bookctrl.h>
#include <wx/colour.h>
#include <wx/panel.h>
#include <wx/timer.h>

class wxSearchCtrl;
class SearchResultList;

/** One searchable control. */
struct SettingsSearchEntry {
  wxWindow* window;  ///< The control itself
  wxString label;    ///< Its visible text
  wxString extra;    ///< Tooltip and group title, searched but not shown
  wxString where;    ///< "Display › Units", shown under the label
  int top_page;      ///< Index in the top-level book
  int sub_page;      ///< Index in the page's sub-notebook, or -1
  /** Set for entries on a page currently hidden (Basic mode). */
  wxWindow* hidden_page = nullptr;
};

/** A sub-page that is currently removed from its notebook (Basic mode). */
struct HiddenSearchPage {
  int top;          ///< Index of its top-level page
  wxWindow* page;   ///< The sub-page window
  wxString title;   ///< Its tab title
};

/**
 * The search bar. Put it above the book; put GetResultsWindow() in the
 * same sizer as the book: the two swap while a search is active.
 */
class SettingsSearchBar : public wxPanel {
public:
  SettingsSearchBar(wxWindow* parent, wxBookCtrlBase* book);

  wxWindow* GetResultsWindow() const;
  void FocusSearch();

  /** Clear the query and put the book back in place of the results. */
  void CancelSearch();

  /** Add a control at the right-hand end of the search row. */
  void AddTrailing(wxWindow* w);

  /**
   * Let search find settings on hidden (advanced) pages. Revealing one calls
   * show_all first, which must re-insert the pages.
   */
  void SetHiddenPages(std::function<std::vector<HiddenSearchPage>()> list,
                      std::function<void()> show_all);

private:
  void BuildIndex();
  void Filter();
  void ShowResults(bool show);
  void Reveal(const SettingsSearchEntry& entry);
  void OnHighlightTimer(wxTimerEvent&);
  void ClearHighlight();

  wxBookCtrlBase* m_book;
  wxSearchCtrl* m_search;
  SearchResultList* m_results;
  std::vector<SettingsSearchEntry> m_index;
  std::vector<const SettingsSearchEntry*> m_shown;
  wxTimer m_highlight_timer;
  wxWindow* m_highlighted;
  wxColour m_saved_bg;
  std::function<std::vector<HiddenSearchPage>()> m_hidden_list;
  std::function<void()> m_show_hidden;
};

#endif  // SETTINGS_SEARCH_H_
