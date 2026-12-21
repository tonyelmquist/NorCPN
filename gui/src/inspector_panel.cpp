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
 * Implement inspector_panel.h -- docked route/mark inspector.
 */

#include <cmath>

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif
#include <wx/aui/aui.h>
#include <wx/vlbox.h>
#include <wx/wrapsizer.h>

#include "model/ais_decoder.h"
#include "model/ais_target_data.h"
#include "model/georef.h"
#include "model/navobj_db.h"
#include "model/navutil_base.h"
#include "model/own_ship.h"
#include "model/route.h"
#include "model/route_point.h"
#include "model/routeman.h"
#include "model/track.h"

#include "canvas_menu.h"
#include "chcanv.h"
#include "inspector_panel.h"
#include "ocpn_aui_manager.h"
#include "top_frame.h"
#include "ui_theme.h"

using ui_theme::Color;

namespace {

const char* const kPaneName = "NorCPNInspector";
InspectorPanel* s_instance = nullptr;

enum {
  kActActivate = 1,
  kActDeactivate,
  kActReverse,
  kActZoom,
  kActNavigateTo,
  kActCenter,
  kActEdit,
  kActDelete,
  kActStopTrack
};

wxString Deg() { return wxString::FromUTF8("\xC2\xB0"); }

wxString FormatDist(double nm) {
  return wxString::Format("%.1f ", toUsrDistance(nm)) + getUsrDistanceUnit();
}

wxString FormatBrg(double brg) {
  if (brg < 0) brg += 360;
  return wxString::Format("%03.0f", brg) + Deg();
}

/** Clear the on-chart "selected" highlight of whatever was shown before. */
void ClearHighlight(Route* r, RoutePoint* p) {
  if (r) r->m_bRtIsSelected = false;
  if (p) p->m_bPtIsSelected = false;
}

}  // namespace

/**
 * The route's waypoints as in the mockup: a numbered circle, the name with
 * a note line under it ("Start", "Passed", "Next · ETA 14:32"), and the
 * leg's bearing and distance stacked on the right. On an active route the
 * waypoint being steered for is filled in and its row tinted.
 */
class WaypointList : public wxVListBox {
public:
  struct Row {
    wxString name, note, brg, dist;
    bool current = false, passed = false;
  };

  explicit WaypointList(wxWindow* parent)
      : wxVListBox(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                   wxBORDER_NONE) {}

  void SetRows(std::vector<Row> rows, bool active) {
    bool same = rows.size() == m_rows.size() && active == m_active;
    for (size_t i = 0; same && i < rows.size(); i++)
      same = rows[i].name == m_rows[i].name && rows[i].note == m_rows[i].note &&
             rows[i].brg == m_rows[i].brg && rows[i].dist == m_rows[i].dist &&
             rows[i].current == m_rows[i].current;
    if (same) return;  // refreshed every 2 s: repaint only on change
    m_rows = std::move(rows);
    m_active = active;
    SetItemCount(m_rows.size());
    Refresh();
  }

protected:
  wxCoord OnMeasureItem(size_t) const override {
    return wxMax(GetCharHeight() * 2 + GetCharWidth() * 2,
                 ui_theme::IsTouch() ? ui_theme::TouchTarget() : 0);
  }

  void OnDrawBackground(wxDC& dc, const wxRect& rect, size_t n) const override {
    if (n >= m_rows.size()) return;
    bool sel = IsSelected(n);
    if (!m_rows[n].current && !sel) return;
    wxColour tint = sel ? ui_theme::Get(Color::Selection) : CurrentTint();
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(tint));
    wxRect r = rect.Deflate(GetCharWidth() / 2, 1);
    dc.DrawRoundedRectangle(r, GetCharWidth());
  }

  void OnDrawItem(wxDC& dc, const wxRect& rect, size_t n) const override {
    if (n >= m_rows.size()) return;
    const Row& row = m_rows[n];
    wxColour text = ui_theme::Get(Color::Text);
    wxColour muted = ui_theme::Get(Color::TextMuted);
    // The route's own colour: red when active (as the chart draws it),
    // the accent otherwise.
    wxColour mark = ui_theme::Get(m_active ? Color::Danger : Color::Accent);
    int cw = GetCharWidth();
    int pad = cw * 3 / 2;
    int cy = rect.y + rect.height / 2;

    // Number in a circle: outlined, or filled for the current waypoint.
    int d = wxMax(GetCharHeight() + cw, cw * 3);
    int cx = rect.x + pad + d / 2;
    dc.SetPen(wxPen(mark, wxMax(2, cw / 4)));
    dc.SetBrush(wxBrush(row.current ? mark : ui_theme::Get(Color::SurfaceRaised)));
    dc.DrawCircle(cx, cy, d / 2);
    wxFont small = GetFont().Smaller();
    dc.SetFont(small.Bold());
    dc.SetTextForeground(row.current ? ui_theme::Get(Color::OnAccent) : mark);
    wxString num = wxString::Format("%d", int(n) + 1);
    wxSize ns = dc.GetTextExtent(num);
    dc.DrawText(num, cx - ns.x / 2, cy - ns.y / 2);

    // Bearing over distance, right-aligned.
    int right = rect.GetRight() - pad;
    dc.SetFont(small);
    dc.SetTextForeground(row.passed ? muted : text);
    wxSize bs = dc.GetTextExtent(row.brg), ds = dc.GetTextExtent(row.dist);
    int numW = wxMax(bs.x, ds.x);
    if (!row.brg.IsEmpty())
      dc.DrawText(row.brg, right - bs.x, cy - bs.y);
    if (!row.dist.IsEmpty()) dc.DrawText(row.dist, right - ds.x, cy);

    // Name over its note, shortened to fit.
    int x = cx + d / 2 + pad;
    int room = right - numW - pad - x;
    auto fit = [&dc, room](wxString s) {
      if (dc.GetTextExtent(s).x <= room) return s;
      while (s.Length() > 1 && dc.GetTextExtent(s + "...").x > room)
        s.RemoveLast();
      return s + wxString::FromUTF8("\xE2\x80\xA6");
    };
    dc.SetFont(GetFont());
    dc.SetTextForeground(row.passed ? muted : text);
    wxString name = fit(row.name);
    wxSize ts = dc.GetTextExtent(name);
    if (row.note.IsEmpty()) {
      dc.DrawText(name, x, cy - ts.y / 2);
    } else {
      dc.DrawText(name, x, cy - ts.y);
      dc.SetFont(small);
      dc.SetTextForeground(row.current ? mark : muted);
      dc.DrawText(fit(row.note), x, cy + 1);
    }
  }

private:
  /** The current row: a faint wash of the route colour over the surface. */
  wxColour CurrentTint() const {
    wxColour a = ui_theme::Get(m_active ? Color::Danger : Color::Accent);
    wxColour b = ui_theme::Get(Color::SurfaceRaised);
    auto mix = [](int x, int y) { return (x * 12 + y * 88) / 100; };
    return wxColour(mix(a.Red(), b.Red()), mix(a.Green(), b.Green()),
                    mix(a.Blue(), b.Blue()));
  }

  std::vector<Row> m_rows;
  bool m_active = false;
};

InspectorPanel::InspectorPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
              wxTAB_TRAVERSAL | wxBORDER_NONE),
      m_timer(this) {
  const int pad = GetCharWidth();
  m_root = new wxBoxSizer(wxVERTICAL);

  auto* header = new wxBoxSizer(wxHORIZONTAL);
  m_kindLabel = new wxStaticText(this, wxID_ANY, "");
  m_kindLabel->SetFont(GetFont().Bold().Scaled(0.85f));
  header->Add(m_kindLabel, 1, wxALIGN_CENTER_VERTICAL);
  m_close = new wxButton(this, wxID_ANY, wxString::FromUTF8("\xE2\x9C\x95"),
                         wxDefaultPosition, wxDefaultSize,
                         wxBU_EXACTFIT | wxBORDER_NONE);
  m_close->SetToolTip(_("Close inspector (Esc)"));
  m_close->Bind(wxEVT_BUTTON, [](wxCommandEvent&) { HideInspector(); });
  header->Add(m_close, 0, wxALIGN_CENTER_VERTICAL);
  m_root->Add(header, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, pad * 2);

  m_name = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition,
                          wxDefaultSize, wxTE_PROCESS_ENTER);
  m_name->SetFont(GetFont().Scaled(1.35f).Bold());
  m_name->SetHint(_("Name"));
  m_name->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { CommitName(); });
  m_name->Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent& e) {
    CommitName();
    e.Skip();
  });
  m_root->Add(m_name, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, pad * 2);

  m_headline = new wxStaticText(this, wxID_ANY, "");
  m_headline->SetFont(GetFont().Scaled(1.15f));
  m_root->Add(m_headline, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, pad * 2);
  m_subline = new wxStaticText(this, wxID_ANY, "");
  m_root->Add(m_subline, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, pad * 2);

  m_actions = new wxWrapSizer(wxHORIZONTAL);
  m_root->Add(m_actions, 0, wxEXPAND | wxALL, pad * 2);

  m_description = new wxStaticText(this, wxID_ANY, "");
  m_root->Add(m_description, 0, wxEXPAND | wxLEFT | wxRIGHT, pad * 2);

  m_legsTitle = new wxStaticText(this, wxID_ANY, _("WAYPOINTS"));
  m_legsTitle->SetFont(GetFont().Bold().Scaled(0.85f));
  m_root->Add(m_legsTitle, 0, wxLEFT | wxRIGHT | wxTOP, pad * 2);
  m_legs = new WaypointList(this);
  // Click or Enter on a waypoint: centre the chart on it.
  auto centre = [this](wxCommandEvent& e) {
    Route* r = GetRoute();
    if (!r || !m_canvas || e.GetSelection() < 0) return;
    RoutePoint* p = r->GetPoint(e.GetSelection() + 1);
    if (p) m_canvas->JumpToPosition(p->m_lat, p->m_lon, m_canvas->GetVPScale());
  };
  m_legs->Bind(wxEVT_LISTBOX, centre);
  m_legs->Bind(wxEVT_LISTBOX_DCLICK, centre);
  m_root->Add(m_legs, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, pad);
  m_legsHint = new wxStaticText(
      this, wxID_ANY,
      _("Drag a waypoint on the chart to move it. Click a waypoint here to "
        "centre the chart on it."));
  m_legsHint->SetFont(GetFont().Smaller());
  m_root->Add(m_legsHint, 0, wxEXPAND | wxALL, pad * 2);

  SetSizer(m_root);

  Bind(wxEVT_TIMER, &InspectorPanel::OnTimer, this);
  Bind(wxEVT_CHAR_HOOK, [](wxKeyEvent& e) {
    if (e.GetKeyCode() == WXK_ESCAPE)
      HideInspector();
    else
      e.Skip();
  });
}

InspectorPanel* InspectorPanel::Get(bool create) {
  if (s_instance || !create) return s_instance;
  wxFrame* frame = top_frame::Get();
  if (!frame || !g_pauimgr) return nullptr;
  s_instance = new InspectorPanel(frame);
  int w = s_instance->GetCharWidth() * 40;
  g_pauimgr->AddPane(s_instance, wxAuiPaneInfo()
                                     .Name(kPaneName)
                                     .Right()
                                     .Layer(2)
                                     .BestSize(w, -1)
                                     .MinSize(w * 3 / 4, -1)
                                     .CaptionVisible(false)
                                     .CloseButton(false)
                                     .PaneBorder(false)
                                     .Floatable(false)
                                     .Hide());
  return s_instance;
}

void InspectorPanel::ShowPane(bool show) {
  wxAuiPaneInfo& pane = g_pauimgr->GetPane(this);
  if (!pane.IsOk()) return;
  if (pane.IsShown() != show) {
    pane.Show(show);
    g_pauimgr->Update();
  }
  if (show)
    m_timer.Start(2000);
  else
    m_timer.Stop();
}

void InspectorPanel::ShowRoute(ChartCanvas* cc, Route* route) {
  InspectorPanel* p = Get(true);
  if (!p || !route) return;
  // A rename typed but not yet committed (no Enter, focus never left the
  // field) belongs to the object being replaced: save it first.
  p->CommitName();
  ClearHighlight(p->GetRoute(), p->GetPoint());
  p->m_canvas = cc;
  p->m_kind = Kind::kRoute;
  p->m_guid = route->m_GUID;
  route->m_bRtIsSelected = true;
  p->Rebuild();
  p->ShowPane(true);
  top_frame::Get()->RefreshAllCanvas(false);
}

void InspectorPanel::ShowMark(ChartCanvas* cc, RoutePoint* point) {
  InspectorPanel* p = Get(true);
  if (!p || !point) return;
  p->CommitName();
  ClearHighlight(p->GetRoute(), p->GetPoint());
  p->m_canvas = cc;
  p->m_kind = Kind::kMark;
  p->m_guid = point->m_GUID;
  point->m_bPtIsSelected = true;
  p->Rebuild();
  p->ShowPane(true);
  top_frame::Get()->RefreshAllCanvas(false);
}

void InspectorPanel::ShowTrack(ChartCanvas* cc, Track* track) {
  InspectorPanel* p = Get(true);
  if (!p || !track) return;
  p->CommitName();
  ClearHighlight(p->GetRoute(), p->GetPoint());
  p->m_canvas = cc;
  p->m_kind = Kind::kTrack;
  p->m_guid = track->m_GUID;
  p->Rebuild();
  p->ShowPane(true);
}

void InspectorPanel::ShowAIS(ChartCanvas* cc, int mmsi) {
  InspectorPanel* p = Get(true);
  if (!p) return;
  p->CommitName();
  ClearHighlight(p->GetRoute(), p->GetPoint());
  p->m_canvas = cc;
  p->m_kind = Kind::kAIS;
  p->m_guid.Clear();
  p->m_mmsi = mmsi;
  p->Rebuild();
  p->ShowPane(true);
}

void InspectorPanel::HideInspector() {
  InspectorPanel* p = Get(false);
  if (!p) return;
  p->CommitName();
  ClearHighlight(p->GetRoute(), p->GetPoint());
  p->m_kind = Kind::kNone;
  p->m_guid.Clear();
  p->ShowPane(false);
  top_frame::Get()->RefreshAllCanvas(false);
}

void InspectorPanel::BringIntoView() {
  InspectorPanel* p = Get(false);
  if (!p || !p->m_canvas) return;
  p->OnAction(p->m_kind == Kind::kRoute || p->m_kind == Kind::kTrack
                  ? kActZoom
                  : kActCenter);
}

bool InspectorPanel::IsInspectorShown() {
  InspectorPanel* p = Get(false);
  return p && g_pauimgr->GetPane(p).IsShown();
}

void InspectorPanel::ApplyColorScheme() {
  if (InspectorPanel* p = Get(false)) p->Theme();
}

Route* InspectorPanel::GetRoute() {
  if (m_kind != Kind::kRoute || !g_pRouteMan) return nullptr;
  return g_pRouteMan->FindRouteByGUID(m_guid);
}

RoutePoint* InspectorPanel::GetPoint() {
  if (m_kind != Kind::kMark || !pWayPointMan) return nullptr;
  return pWayPointMan->FindRoutePointByGUID(m_guid);
}

Track* InspectorPanel::GetTrack() {
  if (m_kind != Kind::kTrack || !g_pRouteMan) return nullptr;
  return g_pRouteMan->FindTrackByGUID(m_guid);
}

bool InspectorPanel::AISExists() {
  return m_kind == Kind::kAIS && g_pAIS &&
         g_pAIS->Get_Target_Data_From_MMSI(m_mmsi) != nullptr;
}

void InspectorPanel::ZoomToBox(double lat0, double lon0, double lat1,
                               double lon1) {
  double clat = (lat0 + lat1) / 2, clon = (lon0 + lon1) / 2;
  double h_m = wxMax(1.0, (lat1 - lat0) * 60 * 1852);
  double w_m = wxMax(1.0, (lon1 - lon0) * 60 * 1852 * cos(clat * M_PI / 180));
  double ppm = 0.8 * wxMin(m_canvas->GetCanvasWidth() / w_m,
                           m_canvas->GetCanvasHeight() / h_m);
  m_canvas->JumpToPosition(clat, clon, ppm);
}

void InspectorPanel::Rebuild() {
  Freeze();
  m_actions->Clear(true);
  auto add = [this](int id, const wxString& label) {
    auto* b = new wxButton(this, wxID_ANY, label);
    if (ui_theme::IsTouch()) {
      b->SetFont(GetFont().Scaled(ui_theme::TouchScale()));
      b->SetMinSize(wxSize(-1, ui_theme::TouchTarget()));
    }
    b->Bind(wxEVT_BUTTON, [this, id](wxCommandEvent&) { OnAction(id); });
    m_actions->Add(b, 0, wxRIGHT | wxBOTTOM, GetCharWidth());
    return b;
  };

  if (Route* r = GetRoute()) {
    m_kindLabel->SetLabel(r->IsActive()
                              ? _("ROUTE") + wxString::FromUTF8(" \xC2\xB7 ") +
                                    _("ACTIVE")
                              : _("ROUTE"));
    m_name->ChangeValue(r->GetName());
    m_name->Enable(!r->m_bIsInLayer);
    if (r->IsActive())
      add(kActDeactivate, _("Stop"));
    else
      add(kActActivate, _("Activate"));
    add(kActZoom, _("Show all"));
    add(kActReverse, _("Reverse"));
    add(kActEdit, _("Edit details..."));
    add(kActDelete, _("Delete"));

    FillWaypoints(r);
    m_legsTitle->Show();
    m_legs->Show();
    m_legsHint->Show();
    m_description->Hide();
  } else if (RoutePoint* p = GetPoint()) {
    wxArrayPtrVoid* routes = g_pRouteMan->GetRouteArrayContaining(p);
    m_kindLabel->SetLabel(routes ? _("ROUTE WAYPOINT") : _("MARK"));
    delete routes;
    m_name->ChangeValue(p->GetName());
    m_name->Enable(!p->m_bIsInLayer);
    add(kActNavigateTo, _("Navigate to"));
    add(kActCenter, _("Center"));
    add(kActEdit, _("Edit details..."));
    add(kActDelete, _("Delete"));
    wxString d = p->GetDescription();
    m_description->SetLabel(d);
    m_description->Show(!d.IsEmpty());
    m_legsTitle->Hide();
    m_legs->Hide();
    m_legsHint->Hide();
  } else if (Track* t = GetTrack()) {
    m_kindLabel->SetLabel(t->IsRunning() ? _("RECORDING TRACK") : _("TRACK"));
    m_name->ChangeValue(t->GetName());
    m_name->Enable(!t->m_bIsInLayer);
    if (t->IsRunning()) add(kActStopTrack, _("Stop recording"));
    add(kActZoom, _("Show all"));
    add(kActEdit, _("Edit details..."));
    add(kActDelete, _("Delete"));
    m_description->Hide();
    m_legsTitle->Hide();
    m_legs->Hide();
    m_legsHint->Hide();
  } else if (m_kind == Kind::kAIS) {
    auto td = g_pAIS ? g_pAIS->Get_Target_Data_From_MMSI(m_mmsi) : nullptr;
    m_kindLabel->SetLabel(
        td ? wxString(_("AIS")) + " · " + td->Get_class_string(true)
           : wxString(_("AIS")));
    m_name->ChangeValue(td ? td->GetFullName()
                           : wxString::Format("%09d", m_mmsi));
    m_name->Enable(false);
    add(kActCenter, _("Center"));
    add(kActEdit, _("Target details..."));
    m_description->SetLabel(
        td ? wxString::Format("MMSI %09d", m_mmsi) + "\n" +
                 td->Get_vessel_type_string()
           : wxString());
    m_description->Show(td != nullptr);
    m_legsTitle->Hide();
    m_legs->Hide();
    m_legsHint->Hide();
  }
  RefreshFigures();
  Theme();
  Layout();
  Thaw();
  if (!m_description->GetLabel().IsEmpty())
    m_description->Wrap(GetClientSize().x - 4 * GetCharWidth());
  if (m_legsHint->IsShown()) {
    m_legsHint->SetLabel(
        _("Drag a waypoint on the chart to move it. Click a waypoint here to "
          "centre the chart on it."));
    m_legsHint->Wrap(GetClientSize().x - 4 * GetCharWidth());
    Layout();
  }
}

void InspectorPanel::FillWaypoints(Route* r) {
  std::vector<WaypointList::Row> rows;
  bool active = r->IsActive();
  int n = r->GetnPoints();
  int cur = active && r->m_pRouteActivePoint
                ? r->GetIndexOf(r->m_pRouteActivePoint)
                : -1;
  // ETAs at the current SOG: range to the active point, then leg by leg.
  bool moving = active && !std::isnan(gSog) && gSog > 0.1 &&
                g_pRouteMan->m_bDataValid;
  double hours = moving ? g_pRouteMan->GetCurrentRngToActivePoint() / gSog : 0;
  wxDateTime now = wxDateTime::Now();
  for (int i = 1; i <= n; i++) {
    RoutePoint* p = r->GetPoint(i);
    if (!p) continue;
    WaypointList::Row row;
    row.name = p->GetName().IsEmpty() ? wxString::Format(_("Waypoint %d"), i)
                                      : p->GetName();
    double dist = 0;
    if (i > 1) {
      RoutePoint* prev = r->GetPoint(i - 1);
      double brg;
      DistanceBearingMercator(p->m_lat, p->m_lon, prev->m_lat, prev->m_lon,
                              &brg, &dist);
      row.brg = FormatBrg(brg);
      row.dist = FormatDist(dist);
    }
    if (cur > 0 && i < cur) {
      row.passed = true;
      row.note = i == 1 ? _("Start") : _("Passed");
    } else if (i == cur) {
      row.current = true;
      row.note = _("Next");
    } else if (i == 1) {
      row.note = _("Start");
    }
    if (moving && i >= cur) {
      if (i > cur) hours += dist / gSog;
      wxDateTime at = now + wxTimeSpan::Seconds(wxLongLong(hours * 3600));
      // Not today: say which day ("Tue 02:40").
      wxString eta = wxString::Format(
          _("ETA %s"), at.Format(at.IsSameDate(now) ? "%H:%M" : "%a %H:%M"));
      row.note = row.note.IsEmpty() ? eta
                                    : row.note + wxString::FromUTF8(" \xC2\xB7 ") + eta;
    }
    rows.push_back(row);
  }
  m_legs->SetRows(std::move(rows), active);
}

void InspectorPanel::RefreshFigures() {
  if (Route* r = GetRoute()) {
    FillWaypoints(r);
    int legs = wxMax(0, r->GetnPoints() - 1);
    m_headline->SetLabel(FormatDist(r->m_route_length) + "  " +
                         wxString::Format(wxPLURAL("%d leg", "%d legs", legs),
                                          legs));
    wxString sub;
    if (r->GetnPoints() > 0 && !std::isnan(gLat) && !std::isnan(gLon)) {
      RoutePoint* first = r->GetPoint(1);
      double brg, dist;
      DistanceBearingMercator(first->m_lat, first->m_lon, gLat, gLon, &brg,
                              &dist);
      sub = wxString::Format(_("Start: %s, %s from ship"), FormatBrg(brg),
                             FormatDist(dist));
    }
    m_subline->SetLabel(sub);
  } else if (Track* t = GetTrack()) {
    m_headline->SetLabel(
        FormatDist(t->Length()) + "  " +
        wxString::Format(_("%d points"), t->GetnPoints()));
    wxString sub;
    TrackPoint* a = t->GetPoint(0);
    TrackPoint* b = t->GetLastPoint();
    if (a && b && a->GetCreateTime().IsValid() &&
        b->GetCreateTime().IsValid()) {
      wxTimeSpan span = b->GetCreateTime() - a->GetCreateTime();
      sub = wxString::Format(_("Started %s, took %s"),
                             a->GetCreateTime().FormatISOCombined(' ').Left(16),
                             span.Format(_("%H h %M min")));
    }
    m_subline->SetLabel(sub);
  } else if (m_kind == Kind::kAIS) {
    auto td = g_pAIS ? g_pAIS->Get_Target_Data_From_MMSI(m_mmsi) : nullptr;
    if (td) {
      m_headline->SetLabel(
          wxString::Format(_("SOG %.1f kn  COG %s"), td->SOG,
                           td->COG > 360 ? wxString("---") : FormatBrg(td->COG)));
      wxString sub = FormatBrg(td->Brg) + ", " + FormatDist(td->Range_NM);
      if (td->bCPA_Valid)
        sub += "\n" + wxString::Format(_("CPA %s in %.0f min"),
                                       FormatDist(td->CPA), td->TCPA);
      m_subline->SetLabel(sub);
    }
  } else if (RoutePoint* p = GetPoint()) {
    m_headline->SetLabel(toSDMM(1, p->m_lat) + "   " + toSDMM(2, p->m_lon));
    wxString sub;
    if (!std::isnan(gLat) && !std::isnan(gLon)) {
      double brg, dist;
      DistanceBearingMercator(p->m_lat, p->m_lon, gLat, gLon, &brg, &dist);
      sub = wxString::Format(_("%s, %s from ship"), FormatBrg(brg),
                             FormatDist(dist));
    }
    m_subline->SetLabel(sub);
  }
}

void InspectorPanel::Theme() {
  ui_theme::Apply(this);
  wxColour surface = ui_theme::Get(Color::Surface);
  wxColour raised = ui_theme::Get(Color::SurfaceRaised);
  wxColour text = ui_theme::Get(Color::Text);
  wxColour muted = ui_theme::Get(Color::TextMuted);
  SetBackgroundColour(surface);
  // An active route's header in the route's red, as the chart draws it.
  Route* active = GetRoute();
  m_kindLabel->SetForegroundColour(ui_theme::Get(
      active && active->IsActive() ? Color::Danger : Color::Accent));
  m_close->SetBackgroundColour(surface);
  m_close->SetForegroundColour(muted);
  m_name->SetBackgroundColour(surface);
  m_name->SetForegroundColour(text);
  m_headline->SetForegroundColour(text);
  m_subline->SetForegroundColour(muted);
  m_description->SetForegroundColour(text);
  m_legs->SetBackgroundColour(raised);
  m_legs->SetForegroundColour(text);
  m_legs->SetSelectionBackground(ui_theme::Get(Color::Selection));
  m_legsTitle->SetForegroundColour(muted);
  m_legsHint->SetForegroundColour(muted);
  m_legs->Refresh();
  // First action is the primary one.
  bool first = true;
  for (wxSizerItem* item : m_actions->GetChildren()) {
    auto* b = dynamic_cast<wxButton*>(item->GetWindow());
    if (!b) continue;
    if (first) {
      // GTK paints only part of a coloured button in dark themes, which
      // looked like a stray patch; there, mark the primary by text colour.
      if (ui_theme::IsDark()) {
        b->SetBackgroundColour(raised);
        b->SetForegroundColour(ui_theme::Get(Color::OnAccent));
      } else {
        b->SetBackgroundColour(ui_theme::Get(Color::Accent));
        b->SetForegroundColour(ui_theme::Get(Color::OnAccent));
      }
      first = false;
    } else {
      b->SetBackgroundColour(raised);
      b->SetForegroundColour(b->GetLabel() == _("Delete")
                                 ? ui_theme::Get(Color::Danger)
                                 : text);
    }
  }
  Refresh();
}

void InspectorPanel::CommitName() {
  if (!m_name->IsModified()) return;
  wxString name = m_name->GetValue().Trim(true).Trim(false);
  if (Route* r = GetRoute()) {
    if (r->m_bIsInLayer) return;
    r->m_RouteNameString = name;
    NavObj_dB::GetInstance().UpdateRoute(r);
  } else if (RoutePoint* p = GetPoint()) {
    if (p->m_bIsInLayer) return;
    p->SetName(name);
    NavObj_dB::GetInstance().UpdateRoutePoint(p);
  } else if (Track* t = GetTrack()) {
    if (t->m_bIsInLayer) return;
    t->SetName(name);
    NavObj_dB::GetInstance().UpdateTrack(t);
  }
  m_name->SetModified(false);
  top_frame::Get()->RefreshAllCanvas(false);
}

void InspectorPanel::OnTimer(wxTimerEvent&) {
  if (m_kind == Kind::kNone) return;
  if (!GetRoute() && !GetPoint() && !GetTrack() &&
      !AISExists()) {  // deleted elsewhere / target lost
    HideInspector();
    return;
  }
  RefreshFigures();
}

void InspectorPanel::OnAction(int id) {
  if (!m_canvas) return;
  CommitName();
  Route* r = GetRoute();
  RoutePoint* p = GetPoint();
  Track* t = GetTrack();
  using A = CanvasMenuHandler::Action;
  auto run = [this, r, p, t](A a) {
    CanvasMenuHandler h(m_canvas, r, t, p, -1, nullptr, nullptr);
    h.RunAction(a);
  };

  switch (id) {
    case kActActivate:
      if (r) run(A::kRouteActivate);
      break;
    case kActDeactivate:
      if (r) run(A::kRouteDeactivate);
      break;
    case kActReverse:
      if (r) run(A::kRouteReverse);
      break;
    case kActNavigateTo:
      if (p) run(A::kMarkNavigateTo);
      break;
    case kActCenter:
      if (p)
        m_canvas->JumpToPosition(p->m_lat, p->m_lon, m_canvas->GetVPScale());
      if (m_kind == Kind::kAIS && g_pAIS) {
        auto td = g_pAIS->Get_Target_Data_From_MMSI(m_mmsi);
        if (td)
          m_canvas->JumpToPosition(td->Lat, td->Lon, m_canvas->GetVPScale());
      }
      break;
    case kActStopTrack:
      if (t && t->IsRunning()) top_frame::Get()->TrackOff();
      break;
    case kActZoom:
      if (r && r->GetnPoints() > 0) {
        double lat0 = 90, lat1 = -90, lon0 = 180, lon1 = -180;
        for (int i = 1; i <= r->GetnPoints(); i++) {
          RoutePoint* q = r->GetPoint(i);
          lat0 = wxMin(lat0, q->m_lat);
          lat1 = wxMax(lat1, q->m_lat);
          lon0 = wxMin(lon0, q->m_lon);
          lon1 = wxMax(lon1, q->m_lon);
        }
        ZoomToBox(lat0, lon0, lat1, lon1);
      }
      if (t && t->GetnPoints() > 0) {
        double lat0 = 90, lat1 = -90, lon0 = 180, lon1 = -180;
        for (int i = 0; i < t->GetnPoints(); i++) {
          TrackPoint* q = t->GetPoint(i);
          lat0 = wxMin(lat0, q->m_lat);
          lat1 = wxMax(lat1, q->m_lat);
          lon0 = wxMin(lon0, q->m_lon);
          lon1 = wxMax(lon1, q->m_lon);
        }
        ZoomToBox(lat0, lon0, lat1, lon1);
      }
      break;
    case kActEdit:
      if (r) m_canvas->ShowRoutePropertiesDialog(_("Route Properties"), r);
      if (p) m_canvas->ShowMarkPropertiesDialog(p);
      if (t) m_canvas->ShowTrackPropertiesDialog(t);
      if (m_kind == Kind::kAIS) ShowAISTargetQueryDialog(m_canvas, m_mmsi);
      break;
    case kActDelete:
      if (r) run(A::kRouteDelete);
      if (p) run(A::kMarkDelete);
      if (t) run(A::kTrackDelete);
      break;
  }

  // The action may have deleted or changed the object.
  CallAfter([this]() {
    if (!GetRoute() && !GetPoint() && !GetTrack() && !AISExists())
      HideInspector();
    else
      Rebuild();
  });
}
