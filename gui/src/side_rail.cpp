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

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include "model/gui_vars.h"
#include "model/idents.h"

#include "chcanv.h"
#include "ocpn_plugin.h"
#include "ocpndc.h"
#include "side_rail.h"
#include "toolbar.h"
#include "ui_theme.h"

using ui_theme::Color;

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
}

void SideRail::DrawGL(ocpnDC& gldc, double displayScale) {
  Layout();
  Draw(gldc, displayScale);
}

bool SideRail::MouseEvent(wxMouseEvent& event) {
  wxPoint p = event.GetPosition();
  bool inMob = m_mobRect.Contains(p);
  bool inRail = m_railRect.Contains(p);
  if (!inMob && !inRail) {
    if (m_mobPressed) {
      m_mobPressed = false;
      m_canvas->Refresh(false);
    }
    return false;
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
