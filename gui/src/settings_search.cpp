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
 * Implement settings_search.h -- search box for the Options dialog.
 */

#include "settings_search.h"

#include <algorithm>
#include <set>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dc.h>
#include <wx/menuitem.h>
#include <wx/radiobox.h>
#include <wx/radiobut.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/srchctrl.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/tooltip.h>
#include <wx/vlbox.h>

#include "command_palette.h"
#include "ui_theme.h"

namespace {

const wxString kSep = wxString::FromUTF8(" \xE2\x80\xBA ");  // " › "

wxString CleanLabel(const wxString& raw) {
  wxString s = wxStripMenuCodes(raw);
  s.Replace("\n", " ");
  s.Trim(true).Trim(false);
  while (s.EndsWith(":")) s.RemoveLast().Trim(true);
  return s;
}

bool Searchable(const wxString& s) {
  if (s.length() < 3) return false;
  for (auto c : s)
    if (wxIsalpha(c)) return true;
  return false;  // numbers, units, punctuation only
}

}  // namespace

/** Results list: setting label, with its location in grey beneath. */
class SearchResultList : public wxVListBox {
public:
  SearchResultList(wxWindow* parent,
                   const std::vector<const SettingsSearchEntry*>& items)
      : wxVListBox(parent, wxID_ANY), m_items(items) {}

  void ApplyTheme() {
    SetBackgroundColour(ui_theme::Get(ui_theme::Color::SurfaceRaised));
    SetSelectionBackground(ui_theme::Get(ui_theme::Color::Accent));
  }

protected:
  wxCoord OnMeasureItem(size_t) const override {
    return GetCharHeight() * 3;
  }

  void OnDrawItem(wxDC& dc, const wxRect& rect, size_t n) const override {
    if (n >= m_items.size()) return;
    const SettingsSearchEntry* e = m_items[n];
    bool sel = IsSelected(n);
    using ui_theme::Color;
    wxColour fg = ui_theme::Get(sel ? Color::OnAccent : Color::Text);
    wxColour dim = ui_theme::Get(sel ? Color::OnAccent : Color::TextMuted);
    int x = rect.x + GetCharWidth() * 2;
    int ch = GetCharHeight();

    dc.SetFont(GetFont());
    dc.SetTextForeground(fg);
    dc.DrawText(e->label, x, rect.y + ch / 2);
    dc.SetFont(GetFont().Smaller());
    dc.SetTextForeground(dim);
    dc.DrawText(e->where, x, rect.y + ch / 2 + ch + 2);
  }

private:
  const std::vector<const SettingsSearchEntry*>& m_items;
};

namespace {

/** Panel holding the result list and a "no matches" note. */
class ResultsPanel : public wxPanel {
public:
  ResultsPanel(wxWindow* parent,
               const std::vector<const SettingsSearchEntry*>& items)
      : wxPanel(parent) {
    auto* box = new wxBoxSizer(wxVERTICAL);
    list = new SearchResultList(this, items);
    empty = new wxStaticText(this, wxID_ANY,
                             _("No settings match. Try another word."));
    box->Add(empty, wxSizerFlags().DoubleBorder());
    box->Add(list, wxSizerFlags(1).Expand());
    SetSizer(box);
  }
  SearchResultList* list;
  wxStaticText* empty;
};

void Walk(wxWindow* win, int top, int sub, const wxString& where,
          std::vector<SettingsSearchEntry>& out) {
  for (wxWindow* child : win->GetChildren()) {
    wxString label;
    if (dynamic_cast<wxCheckBox*>(child) ||
        dynamic_cast<wxRadioButton*>(child) ||
        dynamic_cast<wxStaticBox*>(child) ||
        dynamic_cast<wxStaticText*>(child) ||
        dynamic_cast<wxButton*>(child)) {
      label = CleanLabel(child->GetLabel());
    }
    wxString extra;
    if (wxToolTip* tip = child->GetToolTip()) extra = tip->GetTip();

    if (auto* rb = dynamic_cast<wxRadioBox*>(child)) {
      label = CleanLabel(rb->GetLabel());
      for (unsigned i = 0; i < rb->GetCount(); i++)
        extra << " " << CleanLabel(rb->GetString(i));
    }
    if (Searchable(label)) {
      out.push_back({child, label, extra, where, top, sub});
    }
    Walk(child, top, sub, where, out);
  }
}

}  // namespace

SettingsSearchBar::SettingsSearchBar(wxWindow* parent, wxBookCtrlBase* book)
    : wxPanel(parent),
      m_book(book),
      m_highlight_timer(this),
      m_highlighted(nullptr) {
  auto* box = new wxBoxSizer(wxHORIZONTAL);
  m_search = new wxSearchCtrl(this, wxID_ANY, "", wxDefaultPosition,
                              wxSize(GetCharWidth() * 48, -1),
                              wxTE_PROCESS_ENTER);
  m_search->ShowCancelButton(true);
  m_search->SetDescriptiveText(_("Search all settings"));
  box->AddStretchSpacer();
  box->Add(m_search, wxSizerFlags().Border(wxALL, GetCharWidth()));
  box->AddStretchSpacer();
  SetSizer(box);

  auto* panel = new ResultsPanel(parent, m_shown);
  m_results = panel->list;
  panel->Hide();

  m_search->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { Filter(); });
  m_search->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, [this](wxCommandEvent&) {
    m_search->Clear();
    Filter();
  });
  m_search->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
    int sel = m_results->GetSelection();
    if (sel != wxNOT_FOUND && sel < (int)m_shown.size()) Reveal(*m_shown[sel]);
  });
  m_results->Bind(wxEVT_LISTBOX, [this](wxCommandEvent& ev) {
    int sel = ev.GetSelection();
    if (sel != wxNOT_FOUND && sel < (int)m_shown.size()) Reveal(*m_shown[sel]);
  });
  Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& ev) {
    int n = (int)m_shown.size();
    int sel = m_results->GetSelection();
    bool active = m_results->GetParent()->IsShown();
    switch (ev.GetKeyCode()) {
      case WXK_DOWN:
        if (active && n) m_results->SetSelection(std::min(n - 1, sel + 1));
        return;
      case WXK_UP:
        if (active && n) m_results->SetSelection(std::max(0, sel - 1));
        return;
      case WXK_ESCAPE:
        if (!m_search->IsEmpty()) {  // first Esc clears, second closes
          m_search->Clear();
          Filter();
          return;
        }
        break;
    }
    ev.Skip();
  });
  Bind(wxEVT_TIMER, &SettingsSearchBar::OnHighlightTimer, this);
}

wxWindow* SettingsSearchBar::GetResultsWindow() const {
  return m_results->GetParent();
}

void SettingsSearchBar::FocusSearch() { m_search->SetFocus(); }

void SettingsSearchBar::AddTrailing(wxWindow* w) {
  // Row is [stretch][search][stretch]; put the control after the last
  // stretch, so the search box stays centred.
  GetSizer()->Add(w, wxSizerFlags().CenterVertical().Border(
                         wxLEFT | wxRIGHT, GetCharWidth() * 2));
  Layout();
}

void SettingsSearchBar::SetHiddenPages(
    std::function<std::vector<HiddenSearchPage>()> list,
    std::function<void()> show_all) {
  m_hidden_list = std::move(list);
  m_show_hidden = std::move(show_all);
}

void SettingsSearchBar::BuildIndex() {
  m_index.clear();
  for (size_t top = 0; top < m_book->GetPageCount(); top++) {
    wxWindow* page = m_book->GetPage(top);
    wxString title = CleanLabel(m_book->GetPageText(top));
    if (auto* nb = dynamic_cast<wxBookCtrlBase*>(page)) {
      for (size_t sub = 0; sub < nb->GetPageCount(); sub++) {
        wxString where = title + kSep + CleanLabel(nb->GetPageText(sub));
        Walk(nb->GetPage(sub), top, sub, where, m_index);
      }
    } else {
      Walk(page, top, -1, title, m_index);
    }
  }
  if (m_hidden_list) {
    for (const auto& h : m_hidden_list()) {
      wxString where = CleanLabel(m_book->GetPageText(h.top)) + kSep +
                       CleanLabel(h.title) + " " + _("(advanced)");
      size_t first = m_index.size();
      Walk(h.page, h.top, -1, where, m_index);
      for (size_t i = first; i < m_index.size(); i++)
        m_index[i].hidden_page = h.page;
    }
  }
}

void SettingsSearchBar::Filter() {
  wxString q = m_search->GetValue().Trim(true).Trim(false);
  if (q.IsEmpty()) {
    m_shown.clear();
    m_results->SetItemCount(0);
    ShowResults(false);
    return;
  }
  if (!GetResultsWindow()->IsShown()) BuildIndex();  // pages may have changed

  // Settings search wants whole-word-ish matches, not scattered letters, so
  // only substring (>= 1000) and all-words (600) scores count.
  std::vector<std::pair<int, const SettingsSearchEntry*>> scored;
  std::set<wxString> seen;
  for (const auto& e : m_index) {
    int s = CommandPalette::MatchScore(q, e.label) * 2;
    if (s < 1200) s = CommandPalette::MatchScore(q, e.extra);
    if (s < 600) continue;
    wxString key = e.where + "\n" + e.label;
    if (!seen.insert(key).second) continue;
    scored.push_back({s, &e});
  }
  std::stable_sort(scored.begin(), scored.end(),
                   [](const auto& a, const auto& b) { return a.first > b.first; });
  m_shown.clear();
  for (const auto& s : scored) m_shown.push_back(s.second);

  auto* panel = static_cast<ResultsPanel*>(GetResultsWindow());
  // Colour scheme may have changed since last time.
  panel->SetBackgroundColour(ui_theme::Get(ui_theme::Color::SurfaceRaised));
  panel->empty->SetForegroundColour(
      ui_theme::Get(ui_theme::Color::TextMuted));
  m_results->ApplyTheme();
  panel->empty->Show(m_shown.empty());
  m_results->SetItemCount(m_shown.size());
  m_results->SetSelection(m_shown.empty() ? wxNOT_FOUND : 0);
  m_results->Refresh();
  ShowResults(true);
  panel->Layout();
}

void SettingsSearchBar::CancelSearch() {
  if (!m_search->GetValue().IsEmpty()) m_search->ChangeValue("");
  ShowResults(false);
}

void SettingsSearchBar::ShowResults(bool show) {
  wxWindow* res = GetResultsWindow();
  if (res->IsShown() == show) return;
  m_book->Show(!show);
  res->Show(show);
  GetParent()->Layout();
}

void SettingsSearchBar::Reveal(const SettingsSearchEntry& entry) {
  // Copy: showing hidden pages rebuilds nothing, but keep it independent of
  // m_index anyway.
  SettingsSearchEntry e = entry;
  ShowResults(false);
  if (e.hidden_page && m_show_hidden) {
    m_show_hidden();  // Basic -> Advanced, re-inserting the page
    if (auto* nb = dynamic_cast<wxBookCtrlBase*>(m_book->GetPage(e.top_page)))
      e.sub_page = nb->FindPage(e.hidden_page);
    m_index.clear();  // indices changed; rebuild on next search
  }
  if ((int)m_book->GetSelection() != e.top_page)
    m_book->SetSelection(e.top_page);  // SetSelection: pages init on change
  if (e.sub_page >= 0) {
    auto* nb = dynamic_cast<wxBookCtrlBase*>(m_book->GetPage(e.top_page));
    if (nb && (int)nb->GetSelection() != e.sub_page)
      nb->SetSelection(e.sub_page);
  }
  wxWindow* win = e.window;
  // Scroll and highlight once the page has been laid out.
  CallAfter([this, win]() {
    wxScrolledWindow* sw = nullptr;
    for (wxWindow* p = win->GetParent(); p; p = p->GetParent()) {
      if ((sw = dynamic_cast<wxScrolledWindow*>(p))) break;
      if (p == m_book) break;
    }
    if (sw) {
      int ux, uy;
      sw->GetScrollPixelsPerUnit(&ux, &uy);
      wxPoint rel = win->GetScreenPosition() - sw->GetScreenPosition();
      wxPoint abs = sw->CalcUnscrolledPosition(rel);
      int target = abs.y - sw->GetClientSize().y / 3;
      if (uy > 0) sw->Scroll(-1, std::max(0, target / uy));
    }
    ClearHighlight();
    m_highlighted = win;
    m_saved_bg = win->GetBackgroundColour();
    win->SetBackgroundColour(ui_theme::Get(ui_theme::Color::Highlight));
    win->Refresh();
    if (win->AcceptsFocus()) win->SetFocus();
    m_highlight_timer.StartOnce(2000);
  });
}

void SettingsSearchBar::OnHighlightTimer(wxTimerEvent&) { ClearHighlight(); }

void SettingsSearchBar::ClearHighlight() {
  if (!m_highlighted) return;
  m_highlighted->SetBackgroundColour(m_saved_bg);
  m_highlighted->Refresh();
  m_highlighted = nullptr;
}
