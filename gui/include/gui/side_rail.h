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

class ChartCanvas;
class ocpnDC;
class wxMouseEvent;

class SideRail {
public:
  explicit SideRail(ChartCanvas* canvas) : m_canvas(canvas) {}

  /** Recompute geometry from the canvas and toolbar. Cheap; call per frame. */
  void Layout();

  /** Width in logical pixels covered by the rail, 0 when no rail is shown. */
  int GetWidth() const { return m_railRect.width; }

  void DrawDC(ocpnDC& dc);
  void DrawGL(ocpnDC& gldc, double displayScale);

  /** Returns true when the event was over the rail or MOB button. */
  bool MouseEvent(wxMouseEvent& event);

private:
  void Draw(ocpnDC& dc, double scale);

  ChartCanvas* m_canvas;
  wxRect m_railRect;
  wxRect m_mobRect;
  bool m_mobPressed = false;
};

#endif  // SIDE_RAIL_H_
