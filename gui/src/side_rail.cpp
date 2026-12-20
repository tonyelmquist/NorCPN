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
    if (rail) m_railRect = wxRect(0, 0, 2 * tb.x + tb.width, wxMax(0, bottom));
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
  wxFont small(wxFontInfo(wxMax(7, int(m_apRect.width * 0.17)))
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

  wxFont font(wxFontInfo(wxMax(8, int(m_mobRect.width * 0.2)))
                  .Family(wxFONTFAMILY_SWISS)
                  .Bold());
  dc.SetFont(font);
  dc.SetTextForeground(label);
  wxCoord tw, th;
  dc.GetTextExtent("MOB", &tw, &th);
  dc.DrawText("MOB", cx - tw / 2, b.y + b.height * 0.66 - th / 2);
}

void SideRail::DrawDC(ocpnDC& dc) {
  Layout();
  Draw(dc, 1.0);
  DrawAutopilot(dc, 1.0);
}

void SideRail::DrawGL(ocpnDC& gldc, double displayScale) {
  Layout();
  Draw(gldc, displayScale);
  DrawAutopilot(gldc, displayScale);
}

bool SideRail::MouseEvent(wxMouseEvent& event) {
  wxPoint p = event.GetPosition();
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
