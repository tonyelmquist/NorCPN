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
 * Implement side_rail.h -- left-edge chrome strip and MOB button.
 */

#include <cmath>

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include "model/gui_vars.h"
#include "model/idents.h"

#include "chcanv.h"
#include "ocpn_plugin.h"
#include "ocpndc.h"
#include "autopilot_panel.h"
#include "pypilot_client.h"
#include "side_rail.h"
#include "toolbar.h"
#include "ui_theme.h"
#include "compass.h"
#include "model/comm_vars.h"
#include "model/own_ship.h"

using ui_theme::Color;

SideRail::SideRail(ChartCanvas* canvas) : m_canvas(canvas) {
  m_apListener = pypilot::Client::Get().AddListener([this]() {
    wxString key = AutopilotKey();
    if (key == m_apKey) return;  // heading ticks do not touch the chip
    m_apKey = key;
    m_canvas->Refresh(false);
  });
}

SideRail::~SideRail() {
  pypilot::Client::Get().RemoveListener(m_apListener);
}

wxString SideRail::AutopilotKey() const {
  pypilot::Client& c = pypilot::Client::Get();
  if (!c.IsConnected()) return c.IsConfigured() ? "off" : "";
  if (!c.GetBool("ap.enabled")) return "stby";
  if (!c.IsNumber("ap.heading_command")) return "on";
  double h = c.GetNumber("ap.heading_command");
  if (c.GetString("ap.mode").find("wind") != std::string::npos)
    return wxString::Format("%+.0f", h);
  h = fmod(h, 360.0);
  if (h < 0) h += 360;
  return wxString::Format("%03.0f", h);
}

void SideRail::Layout() {
  wxSize cs = m_canvas->GetClientSize();
  int bottom = cs.y - GetChartbarHeight();
  double mm = m_canvas->GetPixPerMM();

  m_railRect = wxRect();
  bool rail = g_MainToolbar && !g_disable_main_toolbar &&
              g_MainToolbar->IsToolbarShown() &&
              g_MainToolbar->GetOrient() == wxTB_VERTICAL;
  int toolW = 0;
  if (rail) {
    wxRect tb = g_MainToolbar->GetToolbarRect();
    toolW = tb.width;
    // Docked against the left edge: the rail is the toolbar's column,
    // with the toolbar's own left gap repeated on the right.
    rail = tb.x >= 0 && tb.x < tb.width;
    // Full height: the chart bar is floating chips beside the rail now.
    if (rail) m_railRect = wxRect(0, 0, 2 * tb.x + tb.width, cs.y);
  }

  // MOB: full rail width minus a margin, a little taller than wide, so it
  // reads as a distinct, larger target than any tool. Never smaller than
  // ~9 mm, which is a reasonable gloved-finger target.
  int minSide = wxMax(40, int((ui_theme::IsTouch() ? 12 : 9) * mm));
  int w = wxMax(minSide, toolW);
  int h = w * 5 / 4;
  int margin = wxMax(4, int(1.2 * mm));
  int x = rail ? (m_railRect.width - w) / 2 : margin;
  if (rail && x < 2) {
    // Rail narrower than the minimum button: let the button set the width.
    m_railRect.width = w + 2 * margin;
    x = margin;
  }
  // Without a rail, keep clear of the scale bar in the bottom-left corner.
  int y = bottom - h - (rail ? margin : 6 * mm);
  m_mobRect = wxRect(x, y, w, h);

  // Autopilot chip: only on the rail, and only once pypilot is in use
  // (connected now, or a server was chosen).
  // Navigation card in the top-left corner beside the rail, then the
  // search pill: centred over the chart, but right of the card if needed.
  int cw = m_canvas->GetCharWidth();
  int left = m_railRect.width;
  int top = wxMax(6, int(2.5 * mm));
  int gap = wxMax(6, int(2.5 * mm));
  m_navCard.Layout(wxPoint(left + gap, top), cw);
  const wxRect& card = m_navCard.GetRect();

  // GPS pill: top right, left of the compass rose.
  m_gpsRect = wxRect();
  if (m_canvas->GetShowGPS() && !g_PrintingInProgress) {
    wxString key = GpsKey();
    if (key != m_gpsKey || m_gpsText.IsEmpty()) {
      m_gpsKey = key;
      if (key.IsEmpty())
        m_gpsText = _("No GPS");
      else if (key.StartsWith("fix:"))
        m_gpsText = _("GPS fix") + wxString::FromUTF8("  \xC2\xB7  ") +
                    wxString::Format(_("%s sats"), key.Mid(4));
      else
        m_gpsText = _("GPS fix");
      wxScreenDC sdc;
      sdc.SetFont(wxFont(wxFontInfo(wxSize(0, wxMax(10, cw * 13 / 8)))
                             .Family(wxFONTFAMILY_SWISS)));
      m_gpsTextW = sdc.GetTextExtent(m_gpsText).x;
    }
    int ph = wxMax(int(9 * mm), cw * 9 / 2);  // mockup: 36 px
    int pw = m_gpsTextW + ph * 30 / 36 + ph * 2 / 3;
    int right = cs.x - gap;
    ocpnCompass* compass = m_canvas->GetCompass();
    if (compass && compass->IsShown())
      right = compass->GetLogicalRect().x - gap / 2;
    m_gpsRect = wxRect(right - pw, top, pw, ph);
  }

  m_searchRect = wxRect();
  int avail = cs.x - left;
  int sw = wxMin(cw * 50, avail - 2 * cw * 12);  // clear of the compass
  if (!m_gpsRect.IsEmpty())  // and of the GPS pill
    sw = wxMin(sw, 2 * (m_gpsRect.x - gap - left - avail / 2));
  if (sw >= cw * 26 && !g_PrintingInProgress) {
    int sh = wxMax(int(11 * mm), cw * 11 / 2);  // mockup: 44 px at 96 dpi
    if (ui_theme::IsTouch()) sh = wxMax(sh, ui_theme::TouchTarget());
    int sx = left + (avail - sw) / 2;
    if (!card.IsEmpty() && sx < card.GetRight() + gap) {
      sx = card.GetRight() + gap;
      sw = wxMin(sw, cs.x - cw * 12 - sx);  // still clear of the compass
      if (!m_gpsRect.IsEmpty()) sw = wxMin(sw, m_gpsRect.x - gap - sx);
    }
    if (sw >= cw * 26) m_searchRect = wxRect(sx, top, sw, sh);
  }

  m_apKey = AutopilotKey();
  m_apRect = wxRect();
  if (m_railRect.width > 0 && !m_apKey.IsEmpty()) {
    int ah = w * 4 / 5;
    m_apRect = wxRect(x, y - margin - ah, w, ah);
  }
}

void SideRail::DrawAutopilot(ocpnDC& dc, double s) {
  if (m_apRect.IsEmpty()) return;
  wxRect b(m_apRect.x * s, m_apRect.y * s, m_apRect.width * s,
           m_apRect.height * s);
  bool night = ui_theme::IsNight();
  bool engaged = m_apKey != "off" && m_apKey != "stby";
  wxColour fill, label, edge;
  if (engaged) {
    // Engaged is the state to notice: a solid green chip.
    fill = ui_theme::Get(Color::Safe);
    label = night ? ui_theme::Get(Color::Chrome) : *wxWHITE;
    edge = fill;
  } else {
    fill = ui_theme::Get(Color::Chrome);
    label = m_apKey == "off" ? ui_theme::Get(Color::ChromeMuted)
                             : ui_theme::Get(Color::ChromeText);
    edge = ui_theme::Get(Color::ChromeMuted);
  }
  if (m_apPressed) fill = fill.ChangeLightness(engaged ? 80 : 140);
  dc.SetPen(wxPen(edge, wxMax(1, int(s * 1.5))));
  dc.SetBrush(wxBrush(fill));
  dc.DrawRoundedRectangle(b.x, b.y, b.width, b.height, 6 * s);

  int cx = b.x + b.width / 2;
  wxFont small(wxFontInfo(wxMax(7, int(m_apRect.width * 0.17 * s)))
                   .Family(wxFONTFAMILY_SWISS)
                   .Bold());
  dc.SetFont(small);
  dc.SetTextForeground(label);
  wxCoord tw, th;
  dc.GetTextExtent("AP", &tw, &th);
  dc.DrawText("AP", cx - tw / 2, b.y + b.height * 0.3 - th / 2);

  wxString value = m_apKey == "off"    ? wxString::FromUTF8("\xE2\x80\x94")
                   : m_apKey == "stby" ? wxString("STBY")
                   : m_apKey == "on"   ? wxString("ON")
                                       : m_apKey;
  dc.GetTextExtent(value, &tw, &th);
  dc.DrawText(value, cx - tw / 2, b.y + b.height * 0.68 - th / 2);
}

void SideRail::Draw(ocpnDC& dc, double s) {
  auto R = [s](const wxRect& r) {
    return wxRect(r.x * s, r.y * s, r.width * s, r.height * s);
  };

  if (m_railRect.width > 0) {
    wxRect r = R(m_railRect);
    wxColour back = ui_theme::Get(Color::Chrome);
    dc.SetPen(wxPen(back));
    dc.SetBrush(wxBrush(back));
    dc.DrawRectangle(r.x, r.y, r.width, r.height);
    wxColour edge = ui_theme::Get(Color::ChromeBorder);
    dc.SetPen(wxPen(edge, wxMax(1, int(s))));
    dc.DrawLine(r.GetRight(), r.y, r.GetRight(), r.GetBottom());
  }

  // Night: a dark-red button with bright-red label, so it is still the most
  // prominent thing on screen without destroying night vision.
  bool night = ui_theme::IsNight();
  wxColour fill = ui_theme::Get(Color::Danger);
  wxColour label = night ? ui_theme::Get(Color::Chrome) : *wxWHITE;
  if (m_mobPressed) fill = fill.ChangeLightness(80);

  wxRect b = R(m_mobRect);
  dc.SetPen(wxPen(fill));
  dc.SetBrush(wxBrush(fill));
  dc.DrawRoundedRectangle(b.x, b.y, b.width, b.height, 6 * s);

  // Lifebuoy ring above the text.
  int cx = b.x + b.width / 2;
  int ringR = b.width * 0.22;
  int cy = b.y + b.height * 0.36;
  dc.SetPen(wxPen(label, wxMax(2, int(ringR * 0.45))));
  dc.SetBrush(*wxTRANSPARENT_BRUSH);
  dc.DrawCircle(cx, cy, ringR);

  wxFont font(wxFontInfo(wxMax(8, int(m_mobRect.width * 0.2 * s)))
                  .Family(wxFONTFAMILY_SWISS)
                  .Bold());
  dc.SetFont(font);
  dc.SetTextForeground(label);
  wxCoord tw, th;
  dc.GetTextExtent("MOB", &tw, &th);
  dc.DrawText("MOB", cx - tw / 2, b.y + b.height * 0.66 - th / 2);
}

void SideRail::DrawSearch(ocpnDC& dc, double s) {
  if (m_searchRect.IsEmpty()) return;
  wxRect b(m_searchRect.x * s, m_searchRect.y * s, m_searchRect.width * s,
           m_searchRect.height * s);
  int radius = b.height * 0.28;

  // Raised surface over the chart, as the mockup's white pill; in dusk and
  // night the surface tokens go dark/red with everything else.
  wxColour face = ui_theme::Get(Color::SurfaceRaised);
  wxColour muted = ui_theme::Get(Color::TextMuted);
  wxColour text = ui_theme::Get(Color::Text);
  wxColour edge = m_searchHover ? ui_theme::Get(Color::Accent)
                                : ui_theme::Get(Color::Border);
  // A drop shadow: a darker plate a couple of pixels below (opaque: the
  // software renderer has no alpha).
  wxColour shade = ui_theme::Get(Color::Border).ChangeLightness(80);
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(shade));
  dc.DrawRoundedRectangle(b.x, b.y + 2 * s, b.width, b.height, radius);
  dc.SetPen(wxPen(edge, wxMax(1, int(s))));
  dc.SetBrush(wxBrush(face));
  dc.DrawRoundedRectangle(b.x, b.y, b.width, b.height, radius);

  // Magnifier.
  int pad = b.height * 0.32;
  int r = b.height * 0.15;
  int gx = b.x + pad + r, gy = b.y + b.height / 2 - r / 3;
  dc.SetPen(wxPen(text, wxMax(2, int(b.height / 22))));
  dc.SetBrush(*wxTRANSPARENT_BRUSH);
  dc.DrawCircle(gx, gy, r);
  dc.DrawLine(gx + r * 7 / 10, gy + r * 7 / 10, gx + r * 3 / 2, gy + r * 3 / 2);

  // Keycap hint on the right.
#ifdef __WXOSX__
  wxString key = wxString::FromUTF8("\xE2\x8C\x98K");
#else
  wxString key = "Ctrl+K";
#endif
  wxFont kf(wxFontInfo(wxSize(0, wxMax(9, int(b.height * 0.27))))
                .Family(wxFONTFAMILY_SWISS)
                .Bold());
  dc.SetFont(kf);
  wxCoord kw, kh;
  dc.GetTextExtent(key, &kw, &kh);
  int capW = kw + b.height * 0.3, capH = kh + b.height * 0.12;
  int capX = b.GetRight() - pad * 2 / 3 - capW;
  int capY = b.y + (b.height - capH) / 2;
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(ui_theme::Get(Color::Surface)));
  dc.DrawRoundedRectangle(capX, capY, capW, capH, capH * 0.25);
  dc.SetTextForeground(text);
  dc.DrawText(key, capX + (capW - kw) / 2, capY + (capH - kh) / 2);

  // Placeholder text, shortened to fit between the glass and the keycap.
  wxFont f(wxFontInfo(wxSize(0, wxMax(10, int(b.height * 0.32))))
               .Family(wxFONTFAMILY_SWISS));
  dc.SetFont(f);
  dc.SetTextForeground(muted);
  int tx = gx + r * 2 + pad * 2 / 3;
  int room = capX - tx - pad / 2;
  wxString label = _("Search commands and places…");
  wxCoord tw, th;
  dc.GetTextExtent(label, &tw, &th);
  if (tw > room) {
    label = _("Search…");
    dc.GetTextExtent(label, &tw, &th);
  }
  if (tw <= room) dc.DrawText(label, tx, b.y + (b.height - th) / 2);
}

void SideRail::DrawDC(ocpnDC& dc) {
  Layout();
  Draw(dc, 1.0);
  DrawAutopilot(dc, 1.0);
  DrawSearch(dc, 1.0);
  DrawGps(dc, 1.0);
  m_navCard.Draw(dc, 1.0);
}

void SideRail::Tick() {
  bool gps = m_canvas->GetShowGPS() && GpsKey() != m_gpsKey;
  if (m_navCard.Update() || gps) m_canvas->Refresh(false);
}

wxString SideRail::GpsKey() {
  if (!bGPSValid) return "";
  if (g_bSatValid && g_SatsInView > 0)
    return wxString::Format("fix:%d", g_SatsInView);
  return "fix";
}

void SideRail::DrawGps(ocpnDC& dc, double s) {
  if (m_gpsRect.IsEmpty()) return;
  wxRect b(m_gpsRect.x * s, m_gpsRect.y * s, m_gpsRect.width * s,
           m_gpsRect.height * s);
  int radius = b.height * 10 / 36;
  dc.SetPen(*wxTRANSPARENT_PEN);
  dc.SetBrush(wxBrush(ui_theme::Get(Color::Border).ChangeLightness(80)));
  dc.DrawRoundedRectangle(b.x, b.y + 2 * s, b.width, b.height, radius);
  dc.SetPen(wxPen(ui_theme::Get(Color::Border), wxMax(1, int(s))));
  dc.SetBrush(wxBrush(ui_theme::Get(Color::SurfaceRaised)));
  dc.DrawRoundedRectangle(b.x, b.y, b.width, b.height, radius);

  // Status dot: green with a fix, red without. At night both are red, so
  // shape carries it: a bright filled dot with a fix, a hollow ring without.
  int dotR = wxMax(3, b.height * 4 / 36);
  int dx = b.x + b.height * 12 / 36 + dotR, dy = b.y + b.height / 2;
  const bool fix = !m_gpsKey.IsEmpty();
  if (ui_theme::IsNight()) {
    wxColour dot = ui_theme::Get(fix ? Color::Text : Color::Danger);
    dc.SetPen(wxPen(dot, wxMax(1, int(1.5 * s))));
    dc.SetBrush(fix ? wxBrush(dot) : *wxTRANSPARENT_BRUSH);
  } else {
    wxColour dot = ui_theme::Get(fix ? Color::Safe : Color::Danger);
    dc.SetPen(wxPen(dot));
    dc.SetBrush(wxBrush(dot));
  }
  dc.DrawCircle(dx, dy, dotR);

  dc.SetFont(wxFont(
      wxFontInfo(wxSize(0, wxMax(10, int(m_canvas->GetCharWidth() * 13 / 8 * s))))
          .Family(wxFONTFAMILY_SWISS)));
  dc.SetTextForeground(ui_theme::Get(Color::Text));
  wxCoord tw, th;
  dc.GetTextExtent(m_gpsText, &tw, &th);
  dc.DrawText(m_gpsText, dx + dotR + b.height * 8 / 36, b.y + (b.height - th) / 2);
}

void SideRail::DrawGL(ocpnDC& gldc, double displayScale) {
  Layout();
  Draw(gldc, displayScale);
  DrawAutopilot(gldc, displayScale);
  DrawSearch(gldc, displayScale);
  DrawGps(gldc, displayScale);
  m_navCard.Draw(gldc, displayScale);
}

bool SideRail::MouseEvent(wxMouseEvent& event) {
  wxPoint p = event.GetPosition();
  bool inSearch = m_searchRect.Contains(p);
  if (inSearch != m_searchHover) {
    m_searchHover = inSearch;
    m_canvas->Refresh(false);
  }
  if (inSearch) {
    m_canvas->SetCursor(wxCursor(wxCURSOR_HAND));
    if (event.LeftUp()) {
      wxCommandEvent evt(wxEVT_MENU, ID_MENU_COMMAND_PALETTE);
      wxWindow* top = wxGetTopLevelParent(m_canvas);
      if (top) wxPostEvent(top, evt);
    }
    return true;  // never pan or select the chart under the pill
  }
  if (m_gpsRect.Contains(p)) {
    // The data monitor is where to look when the fix is missing.
    m_canvas->SetCursor(wxCursor(wxCURSOR_HAND));
    if (event.LeftUp()) {
      wxCommandEvent evt(wxEVT_MENU, ID_MENU_TOOL_IO_MONITOR);
      wxWindow* top = wxGetTopLevelParent(m_canvas);
      if (top) wxPostEvent(top, evt);
    }
    return true;
  }
  if (m_navCard.GetRect().Contains(p)) {
    m_canvas->SetCursor(wxCursor(wxCURSOR_HAND));
    if (event.LeftUp()) NavCard::OnClick(m_canvas);
    return true;
  }
  bool inMob = m_mobRect.Contains(p);
  bool inRail = m_railRect.Contains(p);
  bool inAp = m_apRect.Contains(p);
  if (!inAp && m_apPressed) {
    m_apPressed = false;
    m_canvas->Refresh(false);
  }
  if (!inMob && !inRail) {
    if (m_mobPressed) {
      m_mobPressed = false;
      m_canvas->Refresh(false);
    }
    return false;
  }

  if (inAp) {
    m_canvas->SetCursor(wxCursor(wxCURSOR_HAND));
    if (event.LeftDown()) {
      m_apPressed = true;
      m_canvas->Refresh(false);
    } else if (event.LeftUp() && m_apPressed) {
      m_apPressed = false;
      m_canvas->Refresh(false);
      pypilot::AutopilotPanel::Toggle();
    }
    return true;
  }

  if (inMob) {
    m_canvas->SetCursor(wxCursor(wxCURSOR_HAND));
    if (event.LeftDown()) {
      m_mobPressed = true;
      m_canvas->Refresh(false);
    } else if (event.LeftUp() && m_mobPressed) {
      m_mobPressed = false;
      m_canvas->Refresh(false);
      wxCommandEvent evt(wxEVT_MENU, ID_MOB);
      wxWindow* top = wxGetTopLevelParent(m_canvas);
      if (top) wxPostEvent(top, evt);
    }
  } else {
    m_canvas->SetCursor(wxCursor(wxCURSOR_ARROW));
  }
  // Swallow everything over the rail so it never pans or selects the chart.
  return true;
}
