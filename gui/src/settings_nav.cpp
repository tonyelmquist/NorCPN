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
 * Implement settings_nav.h -- the Options dialog sidebar.
 */

#include "settings_nav.h"

#include <algorithm>
#include <map>

#include <wx/dc.h>
#include <wx/image.h>
#include <wx/notebook.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/vlbox.h>

#include "model/svg_utils.h"
#include "ocpn_platform.h"
#include "settings_search.h"
#include "ui_theme.h"

extern OCPNPlatform* g_Platform;

namespace {

using ui_theme::Color;

wxColour Mix(const wxColour& a, const wxColour& b, double t) {
  auto ch = [t](int x, int y) { return (unsigned char)(x + (y - x) * t); };
  return wxColour(ch(a.Red(), b.Red()), ch(a.Green(), b.Green()),
                  ch(a.Blue(), b.Blue()));
}

}  // namespace

/** The rows: pages with icons, the open page's tabs indented under it. */
class SettingsNavList : public wxVListBox {
public:
  explicit SettingsNavList(SettingsSidebar* owner)
      : wxVListBox(owner, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                   wxBORDER_NONE),
        m_owner(owner) {
    Bind(wxEVT_LEFT_DOWN, &SettingsNavList::OnLeftDown, this);
    Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
      SetHover(VirtualHitTest(e.GetPosition().y));
      e.Skip();
    });
    Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent& e) {
      SetHover(wxNOT_FOUND);
      e.Skip();
    });
  }

  void SetColours(const wxColour& bg, const wxColour& pill,
                  const wxColour& hover) {
    m_pill = pill;
    m_hoverBg = hover;
    SetBackgroundColour(bg);
    m_icons.clear();
    Refresh();
  }

  int RowHeight(bool sub) const {
    const int ch = GetCharHeight();
    if (sub) return std::max(FromDIP(28), ch * 17 / 10);
    return std::max({FromDIP(40), ch * 23 / 10, ui_theme::TouchTarget()});
  }

protected:
  wxCoord OnMeasureItem(size_t n) const override {
    return RowHeight(m_owner->m_rows[n].sub >= 0);
  }

  void OnDrawBackground(wxDC&, const wxRect&, size_t) const override {}

  void OnDrawItem(wxDC& dc, const wxRect& rect, size_t n) const override {
    const auto& row = m_owner->m_rows[n];
    const bool page = row.sub < 0;
    const bool current = page ? row.top == m_owner->m_currentTop
                              : row.top == m_owner->m_currentTop &&
                                    row.sub == m_owner->m_currentSub;
    const int pad = FromDIP(12);
    const int iconSz = FromDIP(18);
    const int textX = rect.x + pad + iconSz + FromDIP(10);

    if (page && (current || (int)n == m_hover)) {
      wxRect pill = rect.Deflate(0, FromDIP(2));
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.SetBrush(wxBrush(current ? m_pill : m_hoverBg));
      dc.DrawRoundedRectangle(pill, FromDIP(9));
    }

    // The night accent is too dim for text: mark the current row in the
    // brightest ink instead.
    const wxColour accent = ui_theme::Get(
        ui_theme::IsNight() ? Color::Text : Color::Accent);
    const wxColour text = ui_theme::Get(Color::Text);
    const wxColour muted = ui_theme::Get(Color::TextMuted);

    wxFont font = GetFont();
    if (page) {
      if (current) font.SetWeight(wxFONTWEIGHT_BOLD);
      wxColour ink = current ? accent : text;
      wxBitmap bmp = Icon(m_owner->IconFor(row.top), current ? accent : muted,
                          iconSz);
      if (bmp.IsOk())
        dc.DrawBitmap(bmp, rect.x + pad,
                      rect.y + (rect.height - bmp.GetHeight()) / 2, true);
      dc.SetTextForeground(ink);
    } else {
      font = font.Scaled(0.93f);
      if (current) font.SetWeight(wxFONTWEIGHT_BOLD);
      dc.SetTextForeground(current ? accent
                                   : ((int)n == m_hover ? text : muted));
    }
    dc.SetFont(font);

    wxString label = row.label;
    const int room = rect.GetRight() - textX - pad / 2;
    if (dc.GetTextExtent(label).x > room) {
      while (label.length() > 1 &&
             dc.GetTextExtent(label + wxString::FromUTF8("\u2026")).x > room)
        label.RemoveLast();
      label += wxString::FromUTF8("\u2026");
    }
    const int th = dc.GetTextExtent(label).y;
    dc.DrawText(label, textX, rect.y + (rect.height - th) / 2);
  }

private:
  void SetHover(int n) {
    if (n == m_hover) return;
    m_hover = n;
    Refresh();
  }

  void OnLeftDown(wxMouseEvent& e) {
    // Not skipped: rows aren't list selections, they open pages.
    int n = VirtualHitTest(e.GetPosition().y);
    if (n == wxNOT_FOUND || n >= (int)m_owner->m_rows.size()) return;
    SettingsSidebar::Row row = m_owner->m_rows[n];
    CallAfter([this, row]() { m_owner->Activate(row); });
  }

  wxBitmap Icon(const wxString& name, const wxColour& ink, int size) const {
    if (name.IsEmpty()) return wxNullBitmap;
    wxString key = name + ink.GetAsString(wxC2S_HTML_SYNTAX);
    auto it = m_icons.find(key);
    if (it != m_icons.end()) return it->second;
    wxString path = g_Platform->GetSharedDataDir() + "uidata/MUI_flat/" +
                    name + ".svg";
    wxBitmap bmp = LoadSVG(path, size, size);
    if (bmp.IsOk()) {
      wxImage img = bmp.ConvertToImage();
      if (img.HasAlpha()) {
        unsigned char* rgb = img.GetData();
        const size_t px = (size_t)img.GetWidth() * img.GetHeight();
        for (size_t i = 0; i < px; i++) {
          rgb[3 * i] = ink.Red();
          rgb[3 * i + 1] = ink.Green();
          rgb[3 * i + 2] = ink.Blue();
        }
        bmp = wxBitmap(img);
      }
    }
    m_icons[key] = bmp;
    return bmp;
  }

  SettingsSidebar* m_owner;
  int m_hover = wxNOT_FOUND;
  wxColour m_pill;
  wxColour m_hoverBg;
  mutable std::map<wxString, wxBitmap> m_icons;
};

SettingsSidebar::SettingsSidebar(wxWindow* parent, wxBookCtrlBase* book)
    : wxPanel(parent, wxID_ANY), m_book(book) {
  const int pad = FromDIP(12);
  auto* sizer = new wxBoxSizer(wxVERTICAL);

  m_title = new wxStaticText(this, wxID_ANY, _("Settings"));
  wxFont tf = GetFont().Scaled(1.45f * ui_theme::TouchScale());
  tf.SetWeight(wxFONTWEIGHT_BOLD);
  m_title->SetFont(tf);
  sizer->Add(m_title, 0, wxLEFT | wxRIGHT | wxTOP, pad + FromDIP(4));
  sizer->AddSpacer(FromDIP(14));

  m_list = new SettingsNavList(this);
  m_list->SetFont(GetFont().Scaled(1.08f * ui_theme::TouchScale()));
  sizer->Add(m_list, 1, wxEXPAND | wxLEFT | wxRIGHT, pad);

  SetSizer(sizer);
  const int width = std::max(FromDIP(230), GetCharWidth() * 26);
  SetMinSize(wxSize(width, -1));

  // Pages and tabs change under us (page switches, Basic/Advanced, plugin
  // pages); re-reading them is cheap and repaints only on change.
  Bind(wxEVT_IDLE, [this](wxIdleEvent& e) {
    Sync();
    e.Skip();
  });
  Sync();
}

void SettingsSidebar::SetIcon(int top, const wxString& svg) {
  m_icons[top] = svg;
}

wxString SettingsSidebar::IconFor(int top) const {
  auto it = m_icons.find(top);
  return it != m_icons.end() ? it->second : m_defaultIcon;
}

void SettingsSidebar::SetFooter(wxWindow* w) {
  const int pad = FromDIP(12);
  m_rule = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 1));
  m_rule->SetMinSize(wxSize(-1, 1));
  GetSizer()->Add(m_rule, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, pad);
  GetSizer()->Add(w, 0, wxALL, pad + FromDIP(4));
  ApplyTheme();
  Layout();
}

void SettingsSidebar::Sync() {
  std::vector<Row> rows;
  const int sel = m_book->GetSelection();
  int sub = -1;
  for (size_t i = 0; i < m_book->GetPageCount(); i++) {
    rows.push_back({(int)i, -1, m_book->GetPageText(i)});
    if ((int)i != sel) continue;
    auto* nb = dynamic_cast<wxBookCtrlBase*>(m_book->GetPage(i));
    if (!nb || nb->GetPageCount() < 2) continue;
    sub = nb->GetSelection();
    for (size_t j = 0; j < nb->GetPageCount(); j++)
      rows.push_back({(int)i, (int)j, nb->GetPageText(j)});
  }
  if (rows == m_rows && sel == m_currentTop && sub == m_currentSub) return;
  const bool count = rows.size() != m_rows.size() || !(rows == m_rows);
  m_rows = std::move(rows);
  m_currentTop = sel;
  m_currentSub = sub;
  if (count) m_list->SetItemCount(m_rows.size());  // re-measures rows
  m_list->Refresh();
}

void SettingsSidebar::Activate(const Row& row) {
  if (m_search) m_search->CancelSearch();
  if (row.top >= (int)m_book->GetPageCount()) return;
  // SetSelection, not ChangeSelection: the dialog sets pages up on change.
  if (m_book->GetSelection() != row.top) m_book->SetSelection(row.top);
  if (row.sub >= 0) {
    auto* nb = dynamic_cast<wxBookCtrlBase*>(m_book->GetPage(row.top));
    if (nb && row.sub < (int)nb->GetPageCount() &&
        nb->GetSelection() != row.sub)
      nb->SetSelection(row.sub);
  }
  Sync();
}

void SettingsSidebar::ApplyTheme() {
  const wxColour base = GetParent()->GetBackgroundColour();
  const wxColour text = ui_theme::Get(Color::Text);
  const bool dark = ui_theme::IsDark();
  const wxColour bg = Mix(base, text, dark ? 0.04 : 0.035);
  const wxColour pill =
      dark ? Mix(base, text, 0.13) : ui_theme::Get(Color::SurfaceRaised);
  SetBackgroundColour(bg);
  m_title->SetForegroundColour(text);
  m_list->SetColours(bg, pill, Mix(bg, text, 0.06));
  if (m_rule) m_rule->SetBackgroundColour(ui_theme::Get(Color::Border));
  for (wxWindow* w : GetChildren())
    if (w != m_list && w != m_rule && w != m_title) {
      w->SetBackgroundColour(bg);
      w->SetForegroundColour(text);
    }
  Refresh();
}
