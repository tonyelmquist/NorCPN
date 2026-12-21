/***************************************************************************
 *   Copyright (C) 2026 NorCPN contributors                                *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 **************************************************************************/

#include <cmath>
#include <functional>

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif
#include <wx/aui/aui.h>
#include <wx/dcbuffer.h>

#include "autopilot_panel.h"
#include "ocpn_aui_manager.h"
#include "pypilot_client.h"
#include "top_frame.h"
#include "ui_theme.h"

using ui_theme::Color;

namespace pypilot {

namespace {

const char* const kPaneName = "NorCPNAutopilot";
AutopilotPanel* s_instance = nullptr;

wxString Deg() { return wxString::FromUTF8("\xC2\xB0"); }
wxString Dot() { return wxString::FromUTF8("  \xC2\xB7  "); }

/** Updates arrive several times a second: touch a label, and ask for a
 * relayout, only when its text actually changes. */
bool SetText(wxStaticText* t, const wxString& text) {
  if (t->GetLabel() == text) return false;
  t->SetLabel(text);
  return true;
}

/** Show or hide \a w in \a sizer; true if that changed anything. */
bool ShowIn(wxSizer* sizer, wxWindow* w, bool show) {
  if (sizer->IsShown(w) == show) return false;
  sizer->Show(w, show);
  return true;
}
bool ShowIn(wxSizer* sizer, wxSizer* child, bool show) {
  if (sizer->IsShown(child) == show) return false;
  sizer->Show(child, show);
  return true;
}

/** pypilot also reports normal states in these fields; flag real faults. */
bool IsFault(const std::string& s) {
  if (s.empty()) return false;
  for (const char* k : {"FAULT", "OVER", "BAD", "error", "lost"})
    if (s.find(k) != std::string::npos) return true;
  return false;
}

wxString HeadingText(double h) {
  h = std::fmod(h, 360.0);
  if (h < 0) h += 360;
  return wxString::Format("%03.0f", h) + Deg();
}

/** Wind modes steer to an apparent/true wind angle, shown signed. */
bool IsWindMode(const std::string& mode) {
  return mode.find("wind") != std::string::npos;
}

wxString ModeLabel(const std::string& mode) {
  if (mode == "compass") return _("Compass");
  if (mode == "gps") return _("GPS");
  if (mode == "nav") return _("Route");
  if (mode == "wind") return _("Wind");
  if (mode == "true wind") return _("True wind");
  return wxString::FromUTF8(mode.c_str());
}

}  // namespace

void Engage() {
  Client& c = Client::Get();
  if (!c.IsConnected()) return;
  // Hold the course we are on now, as every pypilot client does.
  if (c.IsNumber("ap.heading"))
    c.Set("ap.heading_command", c.GetNumber("ap.heading"));
  c.Set("ap.enabled", true);
}

void Standby() { Client::Get().Set("ap.enabled", false); }

void Steer(int degrees) {
  Client& c = Client::Get();
  if (!c.GetBool("ap.enabled")) return;
  c.Set("ap.heading_command_delta", degrees);
}

/**
 * A large, flat, custom-drawn button. Native buttons cannot take a fill
 * colour on every platform (GTK ignores it), and the helm controls must be
 * big, high-contrast and identical on Mac and the Pi.
 */
class BigButton : public wxWindow {
public:
  enum class Style { kNormal, kPrimary, kDanger, kSelected };

  BigButton(wxWindow* parent, const wxString& label, std::function<void()> fn,
            double heightFactor = 1.0)
      : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                 wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE),
        m_label(label),
        m_fn(std::move(fn)) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    int h = int(wxMax(GetCharHeight() * 2.2, ui_theme::IsTouch()
                                                 ? ui_theme::TouchTarget()
                                                 : 0) *
                heightFactor);
    SetMinSize(wxSize(GetTextExtent(label).x + GetCharWidth() * 3, h));
    Bind(wxEVT_PAINT, &BigButton::OnPaint, this);
    Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent&) {
      if (!IsEnabled()) return;
      m_pressed = true;
      CaptureMouse();
      Refresh();
    });
    Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& e) {
      if (HasCapture()) ReleaseMouse();
      bool fire = m_pressed && GetClientRect().Contains(e.GetPosition());
      m_pressed = false;
      Refresh();
      if (fire && m_fn) m_fn();
    });
    Bind(wxEVT_MOUSE_CAPTURE_LOST,
         [this](wxMouseCaptureLostEvent&) { m_pressed = false; });
  }

  void SetLabelText(const wxString& label) {
    if (label == m_label) return;
    m_label = label;
    Refresh();
  }
  void SetStyle(Style s) {
    if (s == m_style) return;
    m_style = s;
    Refresh();
  }
  bool Enable(bool enable = true) override {
    bool r = wxWindow::Enable(enable);
    Refresh();
    return r;
  }

private:
  void OnPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    wxColour back = GetParent()->GetBackgroundColour();
    dc.SetBackground(wxBrush(back));
    dc.Clear();

    wxColour fill, text;
    switch (m_style) {
      case Style::kPrimary:
      case Style::kSelected:
        fill = ui_theme::Get(Color::Accent);
        text = ui_theme::Get(Color::OnAccent);
        break;
      case Style::kDanger:
        fill = ui_theme::Get(Color::Danger);
        text = ui_theme::IsNight() ? ui_theme::Get(Color::Chrome) : *wxWHITE;
        break;
      default:
        fill = ui_theme::Get(Color::SurfaceRaised);
        text = ui_theme::Get(Color::Text);
    }
    if (!IsEnabled()) {
      fill = ui_theme::Get(Color::SurfaceRaised);
      text = ui_theme::Get(Color::TextMuted);
    } else if (m_pressed) {
      fill = fill.ChangeLightness(ui_theme::IsDark() ? 130 : 85);
    }

    wxRect r = GetClientRect().Deflate(1);
    dc.SetBrush(wxBrush(fill));
    dc.SetPen(m_style == Style::kNormal || !IsEnabled()
                  ? wxPen(ui_theme::Get(Color::Border))
                  : wxPen(fill));
    dc.DrawRoundedRectangle(r, wxMax(4, GetCharWidth() / 2));

    wxFont f = GetFont();
    if (m_style != Style::kNormal) f.MakeBold();
    if (r.height > GetCharHeight() * 3) f = f.Scaled(1.35f);
    dc.SetFont(f);
    dc.SetTextForeground(text);
    wxSize ts = dc.GetTextExtent(m_label);
    dc.DrawText(m_label, r.x + (r.width - ts.x) / 2,
                r.y + (r.height - ts.y) / 2);
  }

  wxString m_label;
  std::function<void()> m_fn;
  Style m_style = Style::kNormal;
  bool m_pressed = false;
};

/** Rudder position: a centre mark and a bar out to port or starboard. */
class RudderBar : public wxWindow {
public:
  explicit RudderBar(wxWindow* parent)
      : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                 wxBORDER_NONE | wxFULL_REPAINT_ON_RESIZE) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(wxSize(-1, GetCharHeight()));
    Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
      wxAutoBufferedPaintDC dc(this);
      dc.SetBackground(wxBrush(GetParent()->GetBackgroundColour()));
      dc.Clear();
      wxRect r = GetClientRect();
      int cy = r.height / 2;
      int bh = wxMax(6, r.height / 2);
      dc.SetPen(*wxTRANSPARENT_PEN);
      dc.SetBrush(wxBrush(ui_theme::Get(Color::SurfaceRaised)));
      dc.DrawRoundedRectangle(0, cy - bh / 2, r.width, bh, bh / 2);
      int cx = r.width / 2;
      double f = wxMax(-1.0, wxMin(1.0, m_angle / m_range));
      int w = int(std::fabs(f) * (r.width / 2));
      // Port red, starboard green, as on the boat.
      dc.SetBrush(wxBrush(f < 0 ? ui_theme::Get(Color::Danger)
                                : ui_theme::Get(Color::Safe)));
      if (w > 0) dc.DrawRectangle(f < 0 ? cx - w : cx, cy - bh / 2, w, bh);
      dc.SetPen(wxPen(ui_theme::Get(Color::Text), 2));
      dc.DrawLine(cx, 0, cx, r.height);
    });
  }
  void SetAngle(double angle, double range) {
    if (angle == m_angle && range == m_range) return;
    m_angle = angle;
    m_range = range > 1 ? range : 30;
    Refresh();
  }

private:
  double m_angle = 0;
  double m_range = 30;
};

AutopilotPanel::AutopilotPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
              wxTAB_TRAVERSAL | wxBORDER_NONE) {
  const int pad = GetCharWidth();
  m_root = new wxBoxSizer(wxVERTICAL);

  auto* header = new wxBoxSizer(wxHORIZONTAL);
  m_title = new wxStaticText(this, wxID_ANY, _("AUTOPILOT"));
  m_title->SetFont(GetFont().Bold().Scaled(0.85f));
  header->Add(m_title, 1, wxALIGN_CENTER_VERTICAL);
  auto* close = new wxButton(this, wxID_ANY, wxString::FromUTF8("\xE2\x9C\x95"),
                             wxDefaultPosition, wxDefaultSize,
                             wxBU_EXACTFIT | wxBORDER_NONE);
  close->SetToolTip(_("Close"));
  close->Bind(wxEVT_BUTTON, [](wxCommandEvent&) { ShowPanel(false); });
  header->Add(close, 0, wxALIGN_CENTER_VERTICAL);
  m_root->Add(header, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, pad * 2);

  m_status = new wxStaticText(this, wxID_ANY, "");
  m_root->Add(m_status, 0, wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, pad * 2);

  m_offline = new wxStaticText(this, wxID_ANY, "");
  m_root->Add(m_offline, 0, wxEXPAND | wxALL, pad * 2);

  m_controls = new wxBoxSizer(wxVERTICAL);

  // Heading and command, large enough to read from the helm.
  auto* figures = new wxFlexGridSizer(2, 2, 0, pad * 3);
  figures->AddGrowableCol(0);
  figures->AddGrowableCol(1);
  m_headingLabel = new wxStaticText(this, wxID_ANY, _("HEADING"));
  m_commandLabel = new wxStaticText(this, wxID_ANY, _("COMMAND"));
  m_heading = new wxStaticText(this, wxID_ANY, "---");
  m_command = new wxStaticText(this, wxID_ANY, "---");
  wxFont big = GetFont().Bold().Scaled(2.6f);
  m_heading->SetFont(big);
  m_command->SetFont(big);
  for (auto* l : {m_headingLabel, m_commandLabel})
    l->SetFont(GetFont().Bold().Scaled(0.8f));
  figures->Add(m_headingLabel);
  figures->Add(m_commandLabel);
  figures->Add(m_heading);
  figures->Add(m_command);
  m_controls->Add(figures, 0, wxEXPAND | wxBOTTOM, pad * 2);

  // Up to five modes: a grid keeps them readable in a narrow pane.
  m_modeRow = new wxGridSizer(3, pad / 2, pad / 2);
  m_controls->Add(m_modeRow, 0, wxEXPAND | wxBOTTOM, pad * 2);

  m_engage = new BigButton(
      this, _("Engage"),
      []() {
        if (Client::Get().GetBool("ap.enabled"))
          Standby();
        else
          Engage();
      },
      1.6);
  m_controls->Add(m_engage, 0, wxEXPAND | wxBOTTOM, pad * 2);

  auto* steer = new wxBoxSizer(wxHORIZONTAL);
  const wxString larr = wxString::FromUTF8("\xE2\x97\x80 ");   // ◀
  const wxString rarr = wxString::FromUTF8(" \xE2\x96\xB6");   // ▶
  for (int d : {-10, -1, 1, 10}) {
    wxString label = d < 0 ? larr + wxString::Format("%d", -d) + Deg()
                           : wxString::Format("%d", d) + Deg() + rarr;
    auto* b = new BigButton(this, label, [d]() { Steer(d); });
    b->SetToolTip(d < 0 ? _("Steer to port") : _("Steer to starboard"));
    m_steer.push_back(b);
    steer->Add(b, 1, wxEXPAND | (d != 10 ? wxRIGHT : 0), pad);
  }
  m_controls->Add(steer, 0, wxEXPAND | wxBOTTOM, pad * 2);

  m_tackRow = new wxBoxSizer(wxHORIZONTAL);
  m_tackPort = new BigButton(this, _("Tack to port"), []() {
    Client::Get().Set("ap.tack.direction", "port");
    Client::Get().Set("ap.tack.state", "begin");
  });
  m_tackStbd = new BigButton(this, _("Tack to starboard"), []() {
    Client::Get().Set("ap.tack.direction", "starboard");
    Client::Get().Set("ap.tack.state", "begin");
  });
  m_tackState = new wxStaticText(this, wxID_ANY, "");
  m_tackCancel = new BigButton(this, _("Cancel tack"), []() {
    Client::Get().Set("ap.tack.state", "none");
  });
  m_tackRow->Add(m_tackPort, 1, wxEXPAND | wxRIGHT, pad);
  m_tackRow->Add(m_tackStbd, 1, wxEXPAND);
  m_tackRow->Add(m_tackState, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, pad);
  m_tackRow->Add(m_tackCancel, 0, wxEXPAND);
  m_controls->Add(m_tackRow, 0, wxEXPAND | wxBOTTOM, pad * 2);

  m_rudderLabel = new wxStaticText(this, wxID_ANY, _("RUDDER"));
  m_rudderLabel->SetFont(GetFont().Bold().Scaled(0.8f));
  m_controls->Add(m_rudderLabel, 0, wxBOTTOM, pad / 2);
  m_rudder = new RudderBar(this);
  m_controls->Add(m_rudder, 0, wxEXPAND | wxBOTTOM, pad * 2);

  m_servo = new wxStaticText(this, wxID_ANY, "");
  m_controls->Add(m_servo, 0, wxEXPAND);

  m_root->Add(m_controls, 0, wxEXPAND | wxLEFT | wxRIGHT, pad * 2);
  m_root->AddStretchSpacer();

  // Server address, at the foot: set once, rarely touched.
  auto* server = new wxBoxSizer(wxHORIZONTAL);
  m_hostLabel = new wxStaticText(this, wxID_ANY, _("Server"));
  server->Add(m_hostLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, pad);
  m_host = new wxTextCtrl(this, wxID_ANY, Client::Get().GetHost(),
                          wxDefaultPosition, wxDefaultSize,
                          wxTE_PROCESS_ENTER);
  m_host->SetToolTip(
      _("Address of the computer running pypilot, e.g. localhost when it "
        "runs on this computer, or the tinypilot's address."));
  auto connect = [this]() { Client::Get().SetHost(m_host->GetValue()); };
  m_host->Bind(wxEVT_TEXT_ENTER, [connect](wxCommandEvent&) { connect(); });
  server->Add(m_host, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, pad);
  m_connect = new BigButton(this, _("Connect"), connect);
  server->Add(m_connect, 0, wxEXPAND);
  m_root->Add(server, 0, wxEXPAND | wxALL, pad * 2);

  SetSizer(m_root);
  Theme();

  m_listener = Client::Get().AddListener([this]() { UpdateFigures(); });
  Bind(wxEVT_CHAR_HOOK, [](wxKeyEvent& e) {
    if (e.GetKeyCode() == WXK_ESCAPE)
      ShowPanel(false);
    else
      e.Skip();
  });
  UpdateFigures();
}

AutopilotPanel::~AutopilotPanel() {
  Client::Get().RemoveListener(m_listener);
  if (s_instance == this) s_instance = nullptr;
}

AutopilotPanel* AutopilotPanel::Get(bool create) {
  if (s_instance || !create) return s_instance;
  wxFrame* frame = top_frame::Get();
  if (!frame || !g_pauimgr) return nullptr;
  Client::Get().Start();
  s_instance = new AutopilotPanel(frame);
  int w = s_instance->GetCharWidth() * 40;
  g_pauimgr->AddPane(s_instance, wxAuiPaneInfo()
                                     .Name(kPaneName)
                                     .Right()
                                     .Layer(2)
                                     .Position(1)
                                     .BestSize(w, -1)
                                     .MinSize(w * 3 / 4, -1)
                                     .CaptionVisible(false)
                                     .CloseButton(false)
                                     .PaneBorder(false)
                                     .Floatable(false)
                                     .Hide());
  return s_instance;
}

void AutopilotPanel::ShowPanel(bool show) {
  AutopilotPanel* p = Get(show);
  if (!p) return;
  wxAuiPaneInfo& pane = g_pauimgr->GetPane(p);
  if (!pane.IsOk() || pane.IsShown() == show) return;
  pane.Show(show);
  g_pauimgr->Update();
  if (show) p->UpdateFigures();
}

void AutopilotPanel::Toggle() { ShowPanel(!IsPanelShown()); }

bool AutopilotPanel::IsPanelShown() {
  AutopilotPanel* p = Get(false);
  return p && g_pauimgr->GetPane(p).IsShown();
}

void AutopilotPanel::ApplyColorScheme() {
  if (AutopilotPanel* p = Get(false)) p->Theme();
}

void AutopilotPanel::Theme() {
  ui_theme::Apply(this);
  for (auto* l : {m_title}) l->SetForegroundColour(ui_theme::Get(Color::Accent));
  for (auto* l : {m_headingLabel, m_commandLabel, m_rudderLabel, m_hostLabel,
                  m_status, m_servo, m_offline})
    l->SetForegroundColour(ui_theme::Get(Color::TextMuted));
  m_heading->SetForegroundColour(ui_theme::Get(Color::Text));
  UpdateFigures();
  Refresh();
}

void AutopilotPanel::RebuildModes() {
  m_modeRow->Clear(true);
  m_modeButtons.clear();
  for (size_t i = 0; i < m_modes.size(); i++) {
    std::string mode = m_modes[i];
    auto* b = new BigButton(this, ModeLabel(mode), [mode]() {
      Client::Get().Set("ap.mode", mode);
    });
    m_modeButtons.push_back(b);
    m_modeRow->Add(b, 1, wxEXPAND);
  }
}

void AutopilotPanel::UpdateFigures() {
  Client& c = Client::Get();
  if (!g_pauimgr || !g_pauimgr->GetPane(this).IsShown())
    return;  // nothing to draw; ShowPanel() catches up

  bool online = c.HasData();
  bool engaged = c.GetBool("ap.enabled");
  std::string mode = c.GetString("ap.mode", "compass");

  bool relayout = false;
  wxString status;
  if (online) {
    status = wxString::Format(_("Connected to %s"), c.GetHost());
    wxString ver = wxString::FromUTF8(c.GetString("ap.version").c_str());
    if (m_status->GetToolTipText() != ver) m_status->SetToolTip(ver);
  } else if (c.IsConnected()) {
    status = wxString::Format(_("Connected to %s, waiting for data"),
                              c.GetHost());
  } else {
    status = wxString::Format(_("Looking for pypilot at %s"), c.GetHost());
  }
  relayout |= SetText(m_status, status);

  if (!online) {
    // Re-wrap only when the width changes: Wrap() is a full relayout of
    // the text.
    int wrap = GetClientSize().x > 50 ? GetClientSize().x - GetCharWidth() * 4
                                      : GetCharWidth() * 36;
    if (wrap != m_offlineWrap) {
      m_offlineWrap = wrap;
      m_offline->SetLabel(
          _("No autopilot connected. pypilot normally runs on the Raspberry "
            "Pi itself (server \"localhost\") or on a tinypilot; enter its "
            "address below."));
      m_offline->Wrap(wrap);
      relayout = true;
    }
  }
  relayout |= ShowIn(m_root, m_offline, !online);
  relayout |= ShowIn(m_root, m_controls, online);

  if (online) {
    // Modes: rebuild only when the list changes.
    std::vector<std::string> modes;
    if (const nlohmann::json* v = c.Value("ap.modes"))
      if (v->is_array())
        for (auto& m : *v)
          if (m.is_string()) modes.push_back(m.get<std::string>());
    if (modes != m_modes) {
      m_modes = modes;
      RebuildModes();
      relayout = true;
    }
    for (size_t i = 0; i < m_modes.size(); i++)
      m_modeButtons[i]->SetStyle(m_modes[i] == mode
                                     ? BigButton::Style::kSelected
                                     : BigButton::Style::kNormal);

    bool wind = IsWindMode(mode);
    auto fmt = [wind](double v) {
      return wind ? wxString::Format("%+.0f", v) + Deg() : HeadingText(v);
    };
    relayout |= SetText(m_heading, c.IsNumber("ap.heading")
                                       ? fmt(c.GetNumber("ap.heading"))
                                       : "---");
    relayout |= SetText(m_command, engaged && c.IsNumber("ap.heading_command")
                                       ? fmt(c.GetNumber("ap.heading_command"))
                                       : "---");
    m_command->SetForegroundColour(ui_theme::Get(
        engaged ? Color::Accent : Color::TextMuted));

    m_engage->SetLabelText(engaged ? _("Standby") : _("Engage"));
    m_engage->SetStyle(engaged ? BigButton::Style::kDanger
                               : BigButton::Style::kPrimary);
    for (auto* b : m_steer) b->Enable(engaged);

    std::string tack = c.GetString("ap.tack.state", "none");
    bool tacking = tack != "none";
    relayout |= ShowIn(m_tackRow, m_tackPort, engaged && !tacking);
    relayout |= ShowIn(m_tackRow, m_tackStbd, engaged && !tacking);
    relayout |= ShowIn(m_tackRow, m_tackState, tacking);
    relayout |= ShowIn(m_tackRow, m_tackCancel, tacking);
    if (tacking) {
      wxString dir = c.GetString("ap.tack.direction") == "port"
                         ? _("to port")
                         : _("to starboard");
      wxString what = tack == "tacking" ? _("Tacking %s") : _("Tack %s in %ds");
      relayout |= SetText(
          m_tackState,
          tack == "tacking"
              ? wxString::Format(what, dir)
              : wxString::Format(what, dir,
                                 int(c.GetNumber("ap.tack.timeout") + 0.5)));
    }

    bool rudder = c.IsNumber("rudder.angle") &&
                  c.GetString("rudder.source", "none") != "none";
    relayout |= ShowIn(m_controls, m_rudderLabel, rudder);
    relayout |= ShowIn(m_controls, m_rudder, rudder);
    if (rudder) {
      double a = c.GetNumber("rudder.angle");
      relayout |=
          SetText(m_rudderLabel, wxString::Format(_("RUDDER  %+.0f"), a) + Deg());
      m_rudder->SetAngle(a, c.GetNumber("rudder.range", 30));
    }

    wxString servo;
    if (c.IsNumber("servo.voltage"))
      servo = wxString::Format("%.1f V", c.GetNumber("servo.voltage"));
    std::string ctl = c.GetString("servo.controller");
    if (!ctl.empty() && ctl != "none")
      servo += (servo.IsEmpty() ? wxString() : Dot()) +
               wxString::FromUTF8(ctl.c_str());
    std::string flags = c.GetString("servo.flags");
    std::string warn = c.GetString("imu.error");
    if (warn.empty()) warn = c.GetString("imu.warning");
    bool alert = false;
    for (const std::string& f : {flags, warn}) {
      if (!IsFault(f)) continue;
      servo += (servo.IsEmpty() ? "" : "\n") + wxString::FromUTF8(f.c_str());
      alert = true;
    }
    if (ctl.empty() || ctl == "none") {
      servo += (servo.IsEmpty() ? "" : "\n") + wxString(_("No motor controller"));
      alert = true;
    }
    relayout |= SetText(m_servo, servo);
    m_servo->SetForegroundColour(
        ui_theme::Get(alert ? Color::Warning : Color::TextMuted));
  }

  m_connect->SetStyle(online ? BigButton::Style::kNormal
                             : BigButton::Style::kPrimary);
  if (relayout) Layout();
}

}  // namespace pypilot
