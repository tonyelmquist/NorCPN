/***************************************************************************
 *   Copyright (C) 2026 NorCPN contributors                                *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 **************************************************************************/

/**
 * \file
 * Navigation data card: the "Active leg" card drawn over the top-left of
 * the chart while a route is active (SOG, COG, XTE / BRG, RNG, TTG). It
 * replaces the legacy route console window.
 */

#ifndef NAV_CARD_H_
#define NAV_CARD_H_

#include <array>

#include <wx/gdicmn.h>
#include <wx/string.h>

class ocpnDC;

class NavCard {
public:
  /**
   * Place the card with its top-left corner at \a origin; \a charW is the
   * canvas character width, used to scale the card. Empty rect when no
   * route is active.
   */
  void Layout(const wxPoint& origin, int charW);
  const wxRect& GetRect() const { return m_rect; }

  void Draw(ocpnDC& dc, double scale);

  /** Recompute the figures; true if anything shown changed (repaint). */
  bool Update();

  /** Open the active route in the inspector (a click on the card). */
  static void OnClick(class ChartCanvas* cc);

private:
  struct Figure {
    wxString label, value, unit;
    bool operator!=(const Figure& o) const {
      return label != o.label || value != o.value || unit != o.unit;
    }
  };
  wxRect m_rect;
  wxString m_leg;  ///< "From → To"
  std::array<Figure, 6> m_figures;
  bool m_active = false;
};

#endif  // NAV_CARD_H_
