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
 * Implement command_palette.h -- Ctrl-K command search.
 */

#include "command_palette.h"

#include <algorithm>

#include <wx/dcclient.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/tokenzr.h>
#include <wx/vlbox.h>

#include "model/idents.h"
#include "model/route.h"
#include "model/route_point.h"
#include "model/routeman.h"
#include "model/track.h"
#include "chcanv.h"
#include "inspector_panel.h"
#include "autopilot_panel.h"
#include "hotkeys_dlg.h"
#include "pluginmanager.h"
#include "top_frame.h"
#include "ui_theme.h"

namespace {

/** Platform spelling of a shortcut: "Ctrl" becomes "Cmd" on macOS. */
wxString Key(const wxString& s) {
#ifdef __WXOSX__
  wxString k(s);
  k.Replace("Ctrl", "Cmd");
  return k;
#else
  return s;
#endif
}

/** Build the full command list; menu commands are posted to \a target. */
std::vector<PaletteCommand> BuildCommands(wxWindow* target) {
  std::vector<PaletteCommand> cmds;
  auto post = [target](int id) {
    return [target, id]() {
      wxCommandEvent ev(wxEVT_MENU, id);
      ev.SetEventObject(target);
      wxPostEvent(target, ev);
    };
  };
  auto add = [&cmds](const wxString& label, const wxString& cat,
                     const wxString& key, const wxString& kw,
                     std::function<void()> fn) {
    cmds.push_back(PaletteCommand{label, cat, key, kw, std::move(fn)});
  };

  const wxString nav = _("Navigate");
  add(_("Zoom in"), nav, "+", "magnify closer", post(ID_MENU_ZOOM_IN));
  add(_("Zoom out"), nav, "-", "farther", post(ID_MENU_ZOOM_OUT));
  add(_("Larger scale chart"), nav, Key("Ctrl ←"), "detail",
      post(ID_MENU_SCALE_IN));
  add(_("Smaller scale chart"), nav, Key("Ctrl →"), "overview",
      post(ID_MENU_SCALE_OUT));
  add(_("Auto follow own ship"), nav, Key("Ctrl A"), "center boat track",
      post(ID_MENU_NAV_FOLLOW));
  add(_("North up"), nav, "", "orientation rotate", post(ID_MENU_CHART_NORTHUP));
  add(_("Course up"), nav, "", "orientation rotate cog",
      post(ID_MENU_CHART_COGUP));
  add(_("Head up"), nav, "", "orientation rotate heading",
      post(ID_MENU_CHART_HEADUP));
  add(_("Toggle full screen"), nav, "F11", "fullscreen",
      post(ID_MENU_UI_FULLSCREEN));

  const wxString rte = _("Routes & marks");
  add(_("Create route"), rte, Key("Ctrl R"), "new plan passage",
      post(ID_MENU_ROUTE_NEW));
  add(_("Route & Mark Manager"), rte, "", "library list tracks layers",
      post(ID_MENU_ROUTE_MANAGER));
  add(_("Drop mark at boat"), rte, Key("Ctrl O"), "waypoint pin",
      post(ID_MENU_MARK_BOAT));
  add(_("Drop mark at cursor"), rte, Key("Ctrl M"), "waypoint pin",
      post(ID_MENU_MARK_CURSOR));
  add(_("Drop man overboard (MOB) marker"), rte, Key("Ctrl Space"),
      "mob emergency", post(ID_MENU_MARK_MOB));
  add(_("Measure distance"), rte, "M", "ruler range bearing",
      post(ID_MENU_TOOL_MEASURE));
  add(_("Toggle tracking"), rte, "", "record track log",
      post(ID_MENU_NAV_TRACK));

  const wxString cht = _("Charts");
  add(_("Toggle chart quilting"), cht, "Q", "blend seamless",
      post(ID_MENU_CHART_QUILTING));
  add(_("Toggle chart outlines"), cht, "O", "boundaries coverage",
      post(ID_MENU_CHART_OUTLINES));
  add(_("Toggle chart bar"), cht, Key("Ctrl B"), "piano",
      post(ID_MENU_UI_CHARTBAR));
  add(_("Toggle ENC text"), cht, "T", "labels names",
      post(ID_MENU_ENC_TEXT));
  add(_("Toggle ENC lights"), cht, "L", "lighthouse beacon",
      post(ID_MENU_ENC_LIGHTS));
  add(_("Toggle ENC depth soundings"), cht, "S", "depth soundings",
      post(ID_MENU_ENC_SOUNDINGS));
  add(_("Toggle ENC anchoring info"), cht, "A", "anchorage",
      post(ID_MENU_ENC_ANCHOR));
  add(_("Toggle ENC data quality"), cht, "U", "zoc accuracy",
      post(ID_MENU_ENC_DATA_QUALITY));
  add(_("Toggle routes, marks and tracks on chart"), cht, "V",
      "navobjects hide show", post(ID_MENU_SHOW_NAVOBJECTS));
  add(_("Toggle tides"), cht, "", "tide stations",
      post(ID_MENU_SHOW_TIDES));
  add(_("Toggle currents"), cht, "", "tidal stream",
      post(ID_MENU_SHOW_CURRENTS));
  add(_("Reload charts"), cht, "", "rescan database",
      post(ID_RELOAD_CHARTS));

  const wxString ais = _("AIS");
  add(_("AIS target list"), ais, "", "ships vessels mmsi",
      post(ID_MENU_AIS_TARGETLIST));
  add(_("Toggle AIS targets"), ais, "", "ships vessels",
      post(ID_MENU_AIS_TARGETS));
  add(_("Toggle moored AIS targets"), ais, "", "anchored",
      post(ID_MENU_AIS_MOORED_TARGETS));
  add(_("Toggle scaled AIS targets"), ais, "", "size",
      post(ID_MENU_AIS_SCALED_TARGETS));
  add(_("Toggle AIS target tracks"), ais, "", "history",
      post(ID_MENU_AIS_TRACKS));
  add(_("Toggle CPA alarm"), ais, "W", "collision warning tcpa",
      post(ID_MENU_AIS_CPAWARNING));
  add(_("Toggle CPA alert dialog"), ais, "", "collision popup",
      post(ID_MENU_AIS_CPADIALOG));
  add(_("Toggle CPA alert sound"), ais, "", "collision audio",
      post(ID_MENU_AIS_CPASOUND));

  const wxString ap = _("Autopilot");
  add(_("Autopilot panel"), ap, "", "pypilot steering helm tiller",
      []() { pypilot::AutopilotPanel::Toggle(); });
  add(_("Engage autopilot"), ap, "", "pypilot auto on hold course",
      []() { pypilot::Engage(); });
  add(_("Autopilot standby"), ap, "", "pypilot off disengage manual",
      []() { pypilot::Standby(); });
  for (int d : {-10, -1, 1, 10}) {
    wxString side = d < 0 ? _("port") : _("starboard");
    add(wxString::Format(_("Autopilot: %d%s to %s"), std::abs(d),
                         wxString::FromUTF8("\xC2\xB0"), side),
        ap, "", "pypilot steer turn adjust course",
        [d]() { pypilot::Steer(d); });
  }

  const wxString app = _("OpenCPN");
  add(_("Settings…"), app, Key("Ctrl ,"), "options preferences",
      post(ID_SETTINGS));
  add(_("Change color scheme"), app, "F5", "day dusk night dark theme",
      post(ID_MENU_UI_COLSCHEME));
  add(_("Data monitor"), app, "E", "nmea debug log connections",
      post(ID_MENU_TOOL_IO_MONITOR));
  add(_("Print chart"), app, "", "paper", post(ID_PRINT));
  add(_("Keyboard shortcuts"), app, "?", "hotkeys keys help", [target]() {
    HotkeysDlg(target).ShowModal();
  });
  add(_("About OpenCPN"), app, "", "help version", post(ID_ABOUT));
  add(_("Welcome tour"), app, "", "help intro onboarding tutorial new",
      post(ID_MENU_WELCOME_TOUR));
  add(_("Quit OpenCPN"), app, Key("Ctrl Q"), "exit close",
      post(ID_MENU_OQUIT));

  // Plugin toolbar tools are commands too.
  if (g_pi_manager) {
    ArrayOfPlugInToolbarTools& tools =
        g_pi_manager->GetPluginToolbarToolArray();
    for (unsigned i = 0; i < tools.GetCount(); i++) {
      PlugInToolbarToolContainer* t = tools.Item(i);
      if (!t || !t->b_viz) continue;
      wxString label = !t->shortHelp.IsEmpty() ? t->shortHelp : t->label;
      if (label.IsEmpty()) continue;
      add(label, _("Plugins"), "", t->longHelp, post(t->id));
    }
  }

  // Places: every named route, mark and track. Picking one shows it in the
  // inspector and brings it into view.
  auto canvas = []() {
    wxFrame* f = top_frame::Get();
    return f ? dynamic_cast<ChartCanvas*>(
                   top_frame::Get()->GetPrimaryCanvasWindow())
             : nullptr;
  };
  auto place = [&cmds](const wxString& label, const wxString& cat,
                       std::function<void()> fn) {
    PaletteCommand c{label, cat, "", "", std::move(fn)};
    c.place = true;
    cmds.push_back(std::move(c));
  };
  if (pRouteList) {
    for (Route* r : *pRouteList) {
      if (!r || !r->IsListed() || r->GetName().IsEmpty()) continue;
      wxString guid = r->m_GUID;
      place(r->GetName(), _("Route"), [canvas, guid]() {
        Route* r = g_pRouteMan ? g_pRouteMan->FindRouteByGUID(guid) : nullptr;
        ChartCanvas* cc = canvas();
        if (!r || !cc) return;
        InspectorPanel::ShowRoute(cc, r);
        InspectorPanel::BringIntoView();
      });
    }
  }
  if (pWayPointMan && pWayPointMan->GetWaypointList()) {
    for (RoutePoint* p : *pWayPointMan->GetWaypointList()) {
      // Free-standing marks; route waypoints are found through their route.
      if (!p || p->m_bIsInRoute || !p->IsListed() || p->GetName().IsEmpty())
        continue;
      wxString guid = p->m_GUID;
      place(p->GetName(), _("Mark"), [canvas, guid]() {
        RoutePoint* p = pWayPointMan->FindRoutePointByGUID(guid);
        ChartCanvas* cc = canvas();
        if (!p || !cc) return;
        InspectorPanel::ShowMark(cc, p);
        InspectorPanel::BringIntoView();
      });
    }
  }
  for (Track* t : g_TrackList) {
    if (!t || !t->IsListed()) continue;
    wxString guid = t->m_GUID;
    place(t->GetName(true), _("Track"), [canvas, guid]() {
      Track* t = g_pRouteMan ? g_pRouteMan->FindTrackByGUID(guid) : nullptr;
      ChartCanvas* cc = canvas();
      if (!t || !cc) return;
      InspectorPanel::ShowTrack(cc, t);
      InspectorPanel::BringIntoView();
    });
  }
  return cmds;
}

}  // namespace

/** Owner-drawn list: label left, category and shortcut right. */
class CommandListBox : public wxVListBox {
public:
  CommandListBox(wxWindow* parent,
                 const std::vector<const PaletteCommand*>& items)
      : wxVListBox(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                   wxBORDER_NONE),
        m_items(items) {
    SetBackgroundColour(ui_theme::Get(ui_theme::Color::SurfaceRaised));
    SetSelectionBackground(ui_theme::Get(ui_theme::Color::Accent));
  }

protected:
  wxCoord OnMeasureItem(size_t) const override {
    // Roomy rows; at least a finger's height in touch layout.
    return wxMax(GetCharHeight() * 2 + 4,
                 ui_theme::IsTouch() ? ui_theme::TouchTarget() : 0);
  }

  void OnDrawItem(wxDC& dc, const wxRect& rect, size_t n) const override {
    if (n >= m_items.size()) return;
    const PaletteCommand* c = m_items[n];
    bool sel = IsSelected(n);
    using ui_theme::Color;
    wxColour fg = ui_theme::Get(sel ? Color::OnAccent : Color::Text);
    wxColour dim = ui_theme::Get(sel ? Color::OnAccent : Color::TextMuted);
    int pad = GetCharWidth() * 2;
    int cy = rect.y + rect.height / 2;

    dc.SetFont(GetFont());
    dc.SetTextForeground(fg);
    wxSize ls = dc.GetTextExtent(c->label);
    dc.DrawText(c->label, rect.x + pad, cy - ls.y / 2);

    int right = rect.GetRight() - pad;
    if (!c->shortcut.IsEmpty()) {
      wxFont bold = GetFont().Bold();
      dc.SetFont(bold);
      wxSize ks = dc.GetTextExtent(c->shortcut);
      dc.SetTextForeground(fg);
      dc.DrawText(c->shortcut, right - ks.x, cy - ks.y / 2);
      right -= ks.x + pad;
      dc.SetFont(GetFont());
    }
    wxFont small = GetFont().Smaller();
    dc.SetFont(small);
    dc.SetTextForeground(dim);
    wxSize cs = dc.GetTextExtent(c->category);
    dc.DrawText(c->category, right - cs.x, cy - cs.y / 2);
  }

private:
  const std::vector<const PaletteCommand*>& m_items;
};

int CommandPalette::MatchScore(const wxString& query, const wxString& text) {
  if (query.IsEmpty()) return 1;
  wxString q = query.Lower().Strip(wxString::both);
  wxString t = text.Lower();
  if (q.IsEmpty()) return 1;

  int pos = t.Find(q);
  if (pos != wxNOT_FOUND) {
    bool word_start = pos == 0 || !wxIsalnum(t[pos - 1]);
    return 1000 + (word_start ? 500 : 0) - pos;
  }

  // Every query word appears somewhere: "enc light" matches.
  wxStringTokenizer tok(q, " ");
  bool all = tok.HasMoreTokens();
  while (tok.HasMoreTokens()) {
    if (t.Find(tok.GetNextToken()) == wxNOT_FOUND) {
      all = false;
      break;
    }
  }
  if (all) return 600;

  // Letters in order: "tgq" matches "Toggle chart quilting".
  size_t ti = 0;
  int gaps = 0;
  for (size_t qi = 0; qi < q.length(); qi++) {
    if (q[qi] == ' ') continue;
    size_t start = ti;
    while (ti < t.length() && t[ti] != q[qi]) ti++;
    if (ti >= t.length()) return 0;
    gaps += ti - start;
    ti++;
  }
  return std::max(1, 300 - gaps * 5);
}

void CommandPalette::Show(wxWindow* parent, wxWindow* target) {
  auto* dlg = new CommandPalette(parent, BuildCommands(target));
  wxRect pr = parent->GetScreenRect();
  wxSize sz = dlg->GetSize();
  dlg->SetPosition(
      wxPoint(pr.x + (pr.width - sz.x) / 2, pr.y + pr.height / 8));
  dlg->wxDialog::Show();
  dlg->Raise();
  dlg->m_search->SetFocus();
}

CommandPalette::CommandPalette(wxWindow* parent,
                               std::vector<PaletteCommand> commands)
    : wxDialog(parent, wxID_ANY, _("Command palette"), wxDefaultPosition,
               wxDefaultSize, wxBORDER_SIMPLE | wxFRAME_FLOAT_ON_PARENT),
      m_all(std::move(commands)),
      m_closing(false) {
  int ch = GetCharHeight();
  int cw = GetCharWidth();

  auto* box = new wxBoxSizer(wxVERTICAL);
  m_search = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                            wxSize(cw * 60, ch * 2), wxTE_PROCESS_ENTER);
  m_search->SetHint(_("Search commands and places, e.g. \"night\""));
  wxFont f = m_search->GetFont();
  f.SetPointSize(f.GetPointSize() + 2);
  m_search->SetFont(f);
  box->Add(m_search, wxSizerFlags().Expand().Border(wxALL, cw));

  m_list = new CommandListBox(this, m_shown);
  m_list->SetMinSize(wxSize(cw * 60, (ch * 2 + 4) * 9));
  m_list->SetCanFocus(false);
  box->Add(m_list, wxSizerFlags(1).Expand());

  auto* hint = new wxStaticText(
      this, wxID_ANY, _("↑↓ to choose · Enter to run · Esc to close"));
  box->Add(hint, wxSizerFlags().Border(wxALL, cw));

  SetSizerAndFit(box);
  ui_theme::Apply(this);  // follows day / dusk / night
  hint->SetForegroundColour(ui_theme::Get(ui_theme::Color::TextMuted));

  m_search->Bind(wxEVT_TEXT, &CommandPalette::OnText, this);
  m_search->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { RunSelected(); });
  m_list->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { RunSelected(); });
  Bind(wxEVT_CHAR_HOOK, &CommandPalette::OnCharHook, this);
  Bind(wxEVT_ACTIVATE, &CommandPalette::OnActivate, this);
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) {
    m_closing = true;
    Destroy();
  });

  Filter();
}

void CommandPalette::Filter() {
  wxString q = m_search->GetValue();
  std::vector<std::pair<int, const PaletteCommand*>> scored;
  for (const auto& c : m_all) {
    if (c.place && q.IsEmpty()) continue;
    int s = c.place ? MatchScore(q, c.label) * 2
                    : std::max({MatchScore(q, c.label) * 2,
                                MatchScore(q, c.category),
                                MatchScore(q, c.keywords)});
    if (s > 0) scored.push_back({s, &c});
  }
  std::stable_sort(scored.begin(), scored.end(),
                   [](const auto& a, const auto& b) { return a.first > b.first; });
  // When some command matches by word, drop scattered-letter matches: they
  // are noise ("night" should not offer "Toggle ENC lights").
  const int kWordMatch = 600;
  bool have_word = !scored.empty() && scored.front().first > kWordMatch;
  m_shown.clear();
  for (const auto& s : scored)
    if (!have_word || s.first > kWordMatch) m_shown.push_back(s.second);

  m_list->SetItemCount(m_shown.size());
  m_list->SetSelection(m_shown.empty() ? wxNOT_FOUND : 0);
  m_list->Refresh();
}

void CommandPalette::RunSelected() {
  int sel = m_list->GetSelection();
  if (sel == wxNOT_FOUND || sel >= (int)m_shown.size()) return;
  auto run = m_shown[sel]->run;  // copy: Destroy() frees m_all
  m_closing = true;
  Hide();
  Destroy();
  if (run) run();
}

void CommandPalette::OnText(wxCommandEvent&) { Filter(); }

void CommandPalette::OnCharHook(wxKeyEvent& ev) {
  int n = (int)m_shown.size();
  int sel = m_list->GetSelection();
  switch (ev.GetKeyCode()) {
    case WXK_ESCAPE:
      Close();
      return;
    case WXK_DOWN:
      if (n) m_list->SetSelection(sel < n - 1 ? sel + 1 : 0);
      return;
    case WXK_UP:
      if (n) m_list->SetSelection(sel > 0 ? sel - 1 : n - 1);
      return;
    case WXK_PAGEDOWN:
      if (n) m_list->SetSelection(std::min(n - 1, sel + 8));
      return;
    case WXK_PAGEUP:
      if (n) m_list->SetSelection(std::max(0, sel - 8));
      return;
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
      RunSelected();
      return;
    default:
      ev.Skip();
  }
}

void CommandPalette::OnActivate(wxActivateEvent& ev) {
  // Clicking anywhere else dismisses the palette, like a popup.
  if (!ev.GetActive() && !m_closing) {
    m_closing = true;
    CallAfter([this]() { Destroy(); });
  }
  ev.Skip();
}
