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
 * Docked autopilot pane for pypilot: engage/standby, heading nudges, mode,
 * tack, rudder and servo status, plus the server address.
 */
#ifndef AUTOPILOT_PANEL_H_
#define AUTOPILOT_PANEL_H_

#include <string>
#include <vector>

#include <wx/panel.h>

class wxBoxSizer;
class wxGridSizer;
class wxStaticText;
class wxTextCtrl;

namespace pypilot {

/** Engage on the current heading. */
void Engage();
void Standby();
/** Change the heading command; positive is to starboard. */
void Steer(int degrees);

class BigButton;
class RudderBar;

class AutopilotPanel : public wxPanel {
public:
  static void Toggle();
  static void ShowPanel(bool show);
  static bool IsPanelShown();
  /** Re-colour after a day/dusk/night change. */
  static void ApplyColorScheme();

  ~AutopilotPanel() override;

private:
  explicit AutopilotPanel(wxWindow* parent);
  static AutopilotPanel* Get(bool create);

  void UpdateFigures();
  void RebuildModes();
  void Theme();

  int m_listener = 0;
  std::vector<std::string> m_modes;

  wxBoxSizer* m_root;
  wxBoxSizer* m_controls;  ///< Hidden while disconnected
  wxStaticText* m_title;
  wxStaticText* m_status;
  wxStaticText* m_offline;
  int m_offlineWrap = -1;  ///< Width m_offline was last wrapped to
  wxStaticText* m_headingLabel;
  wxStaticText* m_heading;
  wxStaticText* m_commandLabel;
  wxStaticText* m_command;
  wxGridSizer* m_modeRow;
  std::vector<BigButton*> m_modeButtons;
  BigButton* m_engage;
  std::vector<BigButton*> m_steer;
  wxBoxSizer* m_tackRow;
  BigButton* m_tackPort;
  BigButton* m_tackStbd;
  wxStaticText* m_tackState;
  BigButton* m_tackCancel;
  wxStaticText* m_rudderLabel;
  RudderBar* m_rudder;
  wxStaticText* m_servo;
  wxStaticText* m_hostLabel;
  wxTextCtrl* m_host;
  BigButton* m_connect;
};

}  // namespace pypilot

#endif  // AUTOPILOT_PANEL_H_
