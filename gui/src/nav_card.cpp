/***************************************************************************
 *   Copyright (C) 2026 NorCPN contributors                                *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 **************************************************************************/

#include <cmath>

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include "model/config_vars.h"
#include "model/gui_vars.h"
#include "model/navutil_base.h"
#include "model/own_ship.h"
#include "model/route.h"
#include "model/route_point.h"
#include "model/routeman.h"

#include "chcanv.h"
#include "inspector_panel.h"
#include "nav_card.h"
#include "ocpndc.h"
#include "ui_theme.h"

using ui_theme::Color;

namespace {

wxString Deg() { return wxString::FromUTF8("\xC2\xB0"); }

wxString Bearing(double deg) {
  deg = fmod(deg, 360.0);
  if (deg < 0) deg += 360;
  if (deg >= 359.5) deg = 0;
  return wxString::Format("%03.0f", deg) + Deg();
}

wxString Distance(double nm) {
  double d = toUsrDistance(nm);
  return wxString::Format(d < 10 ? "%.2f" : "%.1f", d);
}

/** "42 min", "3h 05m", "2d 4h". */
wxString Duration(double hours) {
  long min = lround(hours * 60);
  if (min < 60) return wxString::Format(_("%ld min"), min);
  if (min < 24 * 60) return wxString::Format("%ldh %02ldm", min / 60, min % 60);
  return wxString::Format("%ldd %ldh", min / (24 * 60), (min / 60) % 24);
}

/** A card font at \a size mockup pixels, \a u device pixels each. */
wxFont CardFont(double size, double u, bool bold) {
  wxFontInfo fi(wxSize(0, wxMax(1, int(size * u + 0.5))));
  fi.Family(wxFONTFAMILY_SWISS);
  if (bold) fi.Bold();
  return wxFont(fi);
}

}  // namespace

bool NavCard::Update() {
  Route* route = g_pRouteMan ? g_pRouteMan->GetpActiveRoute() : nullptr;
  bool active = route && !g_bhide_route_console;
  std::array<Figure, 6> f;
  wxString leg;
  if (active) {
    const wxString none = "---";
    bool fix = !std::isnan(gSog) && !std::isnan(gCog);
    bool valid = g_pRouteMan->m_bDataValid;
    bool magOnly = g_bShowMag && !g_bShowTrue;

    f[0] = {_("SOG"), fix ? wxString::Format("%.1f", toUsrSpeed(gSog)) : none,
            fix ? getUsrSpeedUnit() : wxString()};
    f[1] = {_("COG"),
            fix ? Bearing(magOnly ? toMagnetic(gCog) : gCog) : none,
            magOnly && fix ? "M" : ""};

    double rng = valid ? g_pRouteMan->GetCurrentRngToActivePoint() : 0;
    double brg = valid ? g_pRouteMan->GetCurrentBrgToActivePoint() : 0;
    if (valid) {
      double xte = g_pRouteMan->GetCurrentXTEToActivePoint();
      wxString side = g_pRouteMan->GetXTEDir() < 0 ? _("L") : _("R");
      f[2] = {_("XTE"), Distance(xte), getUsrDistanceUnit() + " " + side};
      f[3] = {_("BRG"), Bearing(magOnly ? toMagnetic(brg) : brg),
              magOnly ? "M" : ""};
      f[4] = {_("RNG"), Distance(rng), getUsrDistanceUnit()};
    } else {
      f[2] = {_("XTE"), none, ""};
      f[3] = {_("BRG"), none, ""};
      f[4] = {_("RNG"), none, ""};
    }
    // Time to go at VMG towards the waypoint, as the console's default.
    double vmg = fix && valid ? gSog * cos((brg - gCog) * M_PI / 180.) : 0;
    f[5] = {_("TTG"), vmg > 0.05 ? Duration(rng / vmg) : none, ""};

    RoutePoint* to = route->m_pRouteActivePoint;
    int idx = to ? route->GetIndexOf(to) : -1;
    RoutePoint* from = idx > 1 ? route->GetPoint(idx - 1) : nullptr;
    auto name = [](RoutePoint* p) {
      return p && !p->GetName().IsEmpty() ? p->GetName() : _("Waypoint");
    };
    leg = (from ? name(from) : _("Boat")) + wxString::FromUTF8(" \xE2\x86\x92 ") +
          name(to);
  }

  bool changed = active != m_active || leg != m_leg;
  for (size_t i = 0; i < f.size() && !changed; i++)
    changed = f[i] != m_figures[i];
  m_active = active;
  m_leg = leg;
  m_figures = f;
  return changed;
}

void NavCard::Layout(const wxPoint& origin, int charW) {
  if (!m_active) {
    m_rect = wxRect();
    return;
  }
  // Mockup: 312 px wide at a 7.8 px character width. The height follows
  // the fonts actually used, measured the way Draw() lays them out.
  int w = charW * 40;
  double u = w / 312.0;
  wxScreenDC sdc;
  auto height = [&sdc, u](double size, bool bold) {
    sdc.SetFont(CardFont(size, u, bold));
    return sdc.GetCharHeight();
  };
  int row = height(11, true) + height(26, true);
  int h = int(14 * u) + height(12, true) + int(10 * u) + 2 * row +
          int(12 * u) + int(16 * u);
  m_rect = wxRect(origin, wxSize(w, h));
}

void NavCard::Draw(ocpnDC& dc, double s) {
  if (m_rect.IsEmpty()) return;
  wxRect b(m_rect.x * s, m_rect.y * s, m_rect.width * s, m_rect.height * s);
  double u = b.width / 312.0;  // one mockup pixel
  auto px = [u](double v) { return wxMax(1, int(v * u + 0.5)); };

  wxColour face = ui_theme::Get(Color::SurfaceRaised);
  wxColour text = ui_theme::Get(Color::Text);
  wxColour muted = ui_theme::Get(Color::TextMuted);
  wxColour shade = ui_theme::Get(Color::Border).ChangeLightness(80);

  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(shade));
  dc.DrawRoundedRectangle(b.x, b.y + px(2), b.width, b.height, px(14));
  dc.SetPen(wxPen(ui_theme::Get(Color::Border), wxMax(1, int(s))));
  dc.SetBrush(wxBrush(face));
  dc.DrawRoundedRectangle(b.x, b.y, b.width, b.height, px(14));

  auto font = [u](double size, bool bold) { return CardFont(size, u, bold); };
  wxCoord tw, th;

  // Header: "Active leg" left, "From → To" right (shortened to fit).
  int x0 = b.x + px(16), x1 = b.GetRight() - px(16);
  int y = b.y + px(14);
  dc.SetFont(font(12, true));
  dc.SetTextForeground(muted);
  wxString title = _("Active leg");
  dc.GetTextExtent(title, &tw, &th);
  dc.DrawText(title, x0, y);
  int titleW = tw;
  dc.SetFont(font(12, false));
  wxString leg = m_leg;
  dc.GetTextExtent(leg, &tw, &th);
  while (tw > x1 - x0 - titleW - px(12) && leg.Length() > 3) {
    leg = leg.Left(leg.Length() - 2) + wxString::FromUTF8("\xE2\x80\xA6");
    dc.GetTextExtent(leg, &tw, &th);
  }
  dc.DrawText(leg, x1 - tw, y);
  y += th + px(10);

  // 3 x 2 grid: small caps label over a large value with its unit.
  int colW = (x1 - x0 + px(8)) / 3;
  wxFont labelFont = font(11, true), valueFont = font(26, true),
         unitFont = font(13, false);
  int rowH = 0;
  for (size_t i = 0; i < m_figures.size(); i++) {
    const Figure& f = m_figures[i];
    int cx = x0 + int(i % 3) * colW;
    int cy = y + int(i / 3) * (rowH + px(12));
    dc.SetFont(labelFont);
    dc.SetTextForeground(muted);
    dc.GetTextExtent(f.label, &tw, &th);
    dc.DrawText(f.label, cx, cy);
    int vy = cy + th;
    // Value and unit must fit the column: step the value font down for
    // long figures (a range of thousands of miles), then drop the unit.
    int room = colW - px(8);
    wxCoord vw, vh, uw = 0, uh = 0;
    dc.SetFont(unitFont);
    if (!f.unit.IsEmpty()) dc.GetTextExtent(f.unit, &uw, &uh);
    wxFont vf = valueFont;
    dc.SetFont(vf);
    dc.GetTextExtent(f.value, &vw, &vh);
    int fullH = vh;
    for (double size = 24; vw + px(3) + uw > room && size >= 14; size -= 2) {
      vf = font(size, true);
      dc.SetFont(vf);
      dc.GetTextExtent(f.value, &vw, &vh);
    }
    bool showUnit = !f.unit.IsEmpty() && vw + px(3) + uw <= room;
    int valueY = vy + (fullH - vh);  // keep the baseline when shrunk
    dc.SetTextForeground(text);
    dc.DrawText(f.value, cx, valueY);
    vh = fullH;
    if (showUnit) {
      dc.SetFont(unitFont);
      dc.SetTextForeground(muted);
      // Baseline-ish: bottom of the unit near the bottom of the value.
      dc.DrawText(f.unit, cx + vw + px(3), vy + vh - uh - px(3));
    }
    rowH = th + vh;
  }
}

void NavCard::OnClick(ChartCanvas* cc) {
  Route* route = g_pRouteMan ? g_pRouteMan->GetpActiveRoute() : nullptr;
  if (route && cc) InspectorPanel::ShowRoute(cc, route);
}
