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
 * Welcome tour: a few non-modal cards introducing the NorCPN interface
 * (side rail and MOB, command palette, inspector, night mode, charts).
 * Shown once after first start; reopen from Help or the command palette.
 */

#ifndef WELCOME_TOUR_H_
#define WELCOME_TOUR_H_

class wxWindow;

namespace welcome_tour {

/** Show the tour now. */
void Show(wxWindow* frame);

/** Show the tour if it has never been shown (and not disabled for tests). */
void MaybeShowOnStartup(wxWindow* frame);

}  // namespace welcome_tour

#endif  // WELCOME_TOUR_H_
