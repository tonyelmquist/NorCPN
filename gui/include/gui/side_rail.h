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
 * Side rail: a full-height strip of overlay chrome down the left edge of the
 * primary chart canvas, which hosts the main toolbar, plus a separate,
 * always-visible Man Overboard button.
 *
 * The rail is drawn only when the main toolbar is vertical and docked at the
 * left edge (the default). Otherwise just the MOB button is drawn, floating
 * at the bottom-left of the chart.
 */

#ifndef SIDE_RAIL_H_
#define SIDE_RAIL_H_

#include <wx/gdicmn.h>
#include <wx/string.h>

#include "nav_card.h"

class ChartCanvas;
class ocpnDC;
class wxMouseEvent;

class SideRail {
public:
  explicit SideRail(ChartCanvas* canvas);
  ~SideRail();

  /** Recompute geometry from the canvas and toolbar. Cheap; call per frame. */
  void Layout();

  /** Width in logical pixels covered by the rail, 0 when no rail is shown. */
  int GetWidth() const { return m_railRect.width; }

  void DrawDC(ocpnDC& dc);
  void DrawGL(ocpnDC& gldc, double displayScale);

  /** Returns true when the event was over the rail or MOB button. */
  bool MouseEvent(wxMouseEvent& event);

  /** Once a second: refresh the navigation card's figures, repainting the
   * chart only if they changed. */
  void Tick();

private:
  void Draw(ocpnDC& dc, double scale);
  void DrawAutopilot(ocpnDC& dc, double scale);
  /** The "Search commands and places" pill at the top of the chart; opens
   * the command palette. */
  void DrawSearch(ocpnDC& dc, double scale);
  /** The GPS status pill at the top right, left of the compass. */
  void DrawGps(ocpnDC& dc, double scale);
  /** GPS state the pill shows ("", "fix", "fix:9"); repaint on change. */
  static wxString GpsKey();
  /** What the autopilot chip shows; repaint only when it changes. */
  wxString AutopilotKey() const;

  ChartCanvas* m_canvas;
  wxRect m_railRect;
  wxRect m_mobRect;
  wxRect m_apRect;  ///< Autopilot chip above MOB; empty when not shown
  wxRect m_searchRect;  ///< Search pill; empty when the chart is too narrow
  bool m_searchHover = false;
  wxRect m_gpsRect;  ///< GPS pill; empty on canvases without GPS status
  wxString m_gpsKey;
  wxString m_gpsText;
  int m_gpsTextW = 0;  ///< Measured width of m_gpsText (logical px)
  NavCard m_navCard;  ///< "Active leg" card, top-left of the chart
  bool m_mobPressed = false;
  bool m_apPressed = false;
  int m_apListener = 0;
  wxString m_apKey;
};

#endif  // SIDE_RAIL_H_
