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
 * Inspector: a panel docked at the right of the main window that shows the
 * route or mark the user double-clicked. Name, key figures and the
 * common actions are there at a glance, without the modal properties
 * dialogs, which stay one click away ("Edit details...").
 */

#ifndef INSPECTOR_PANEL_H_
#define INSPECTOR_PANEL_H_

#include <wx/panel.h>
#include <wx/timer.h>

class ChartCanvas;
class Route;
class RoutePoint;
class Track;
class wxButton;
class WaypointList;
class wxStaticText;
class wxTextCtrl;
class wxBoxSizer;
class wxWrapSizer;

class InspectorPanel : public wxPanel {
public:
  /** Show \a route in the inspector, creating and docking it if needed. */
  static void ShowRoute(ChartCanvas* cc, Route* route);
  /** Show \a point (a mark or route waypoint) in the inspector. */
  static void ShowMark(ChartCanvas* cc, RoutePoint* point);
  /** Show a recorded (or the active) track. */
  static void ShowTrack(ChartCanvas* cc, Track* track);
  /** Show an AIS target; its figures refresh live. */
  static void ShowAIS(ChartCanvas* cc, int mmsi);
  /** Hide the inspector if it exists. */
  static void HideInspector();
  /** Re-colour after a day/dusk/night change. */
  static void ApplyColorScheme();
  static bool IsInspectorShown();
  /** Pan/zoom the chart so the object shown is in view. */
  static void BringIntoView();

private:
  explicit InspectorPanel(wxWindow* parent);
  static InspectorPanel* Get(bool create);

  void ShowPane(bool show);
  void Rebuild();
  void RefreshFigures();
  void Theme();
  Route* GetRoute();
  RoutePoint* GetPoint();
  Track* GetTrack();
  bool AISExists();
  void ZoomToBox(double lat0, double lon0, double lat1, double lon1);
  void CommitName();
  /** Fill the waypoint list from the route (notes and ETAs included). */
  void FillWaypoints(Route* r);
  void OnTimer(wxTimerEvent&);
  void OnAction(int id);

  enum class Kind { kNone, kRoute, kMark, kTrack, kAIS };
  int m_mmsi = 0;
  Kind m_kind = Kind::kNone;
  wxString m_guid;  ///< Looked up on each use: objects can vanish under us
  ChartCanvas* m_canvas = nullptr;

  wxStaticText* m_kindLabel;
  wxButton* m_close;
  wxTextCtrl* m_name;
  wxStaticText* m_headline;
  wxStaticText* m_subline;
  wxStaticText* m_description;
  wxStaticText* m_legsTitle;  ///< "WAYPOINTS"
  WaypointList* m_legs;
  wxStaticText* m_legsHint;   ///< How to edit the route on the chart
  wxWrapSizer* m_actions;
  wxBoxSizer* m_root;
  wxTimer m_timer;
};

#endif  // INSPECTOR_PANEL_H_
