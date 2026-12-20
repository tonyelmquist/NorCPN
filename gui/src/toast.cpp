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
 * Implement toast.h -- non-modal notices on the main window.
 */

#include <algorithm>
#include <vector>

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif
#include <wx/dialog.h>
#include <wx/timer.h>

#include "toast.h"
#include "top_frame.h"
#include "ui_theme.h"

using ui_theme::Color;

namespace {

class ToastWindow;
std::vector<ToastWindow*> s_toasts;
bool s_frame_hooked = false;

void LayoutToasts();

class ToastWindow : public wxPanel {
public:
  ToastWindow(wxWindow* frame, const wxString& title, const wxString& message,
              toast::Level level, int seconds)
      : wxPanel(frame, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                wxBORDER_NONE),
        m_timer(this) {
    const int pad = GetCharWidth() * 3 / 2;
    const int maxw = GetCharWidth() * 56;
    wxColour back = ui_theme::Get(Color::Chrome);
    wxColour text = ui_theme::Get(Color::ChromeText);
    wxColour muted = ui_theme::Get(Color::ChromeMuted);
    wxColour bar = level == toast::Level::kError     ? ui_theme::Get(Color::Danger)
                   : level == toast::Level::kWarning ? ui_theme::Get(Color::Warning)
                                                     : ui_theme::Get(Color::Accent);
    SetBackgroundColour(back);
    if (ui_theme::IsTouch()) SetFont(GetFont().Scaled(ui_theme::TouchScale()));

    auto* row = new wxBoxSizer(wxHORIZONTAL);
    auto* stripe = new wxPanel(this, wxID_ANY, wxDefaultPosition,
                               wxSize(GetCharWidth() / 2 + 2, -1));
    stripe->SetBackgroundColour(bar);
    row->Add(stripe, 0, wxEXPAND);

    auto* col = new wxBoxSizer(wxVERTICAL);
    if (!title.IsEmpty()) {
      auto* t = new wxStaticText(this, wxID_ANY, title);
      t->SetFont(GetFont().Bold());
      t->SetForegroundColour(text);
      col->Add(t, 0, wxBOTTOM, pad / 3);
    }
    auto* m = new wxStaticText(this, wxID_ANY, message);
    m->SetForegroundColour(text);
    m->Wrap(maxw);
    col->Add(m, 0);
    row->Add(col, 1, wxALL, pad);

    auto* close = new wxStaticText(this, wxID_ANY,
                                   wxString::FromUTF8("\xE2\x9C\x95"));
    close->SetForegroundColour(muted);
    close->SetToolTip(_("Dismiss"));
    row->Add(close, 0, wxTOP | wxRIGHT, pad);
    SetSizer(row);
    row->SetMinSize(wxSize(GetCharWidth() * 44, -1));  // even stack edges
    Fit();

    // Click anywhere on the toast dismisses it.
    auto dismiss = [this](wxMouseEvent&) { Dismiss(); };
    Bind(wxEVT_LEFT_UP, dismiss);
    for (wxWindow* c : GetChildren()) c->Bind(wxEVT_LEFT_UP, dismiss);

    if (seconds > 0) {
      Bind(wxEVT_TIMER, [this](wxTimerEvent&) { Dismiss(); });
      m_timer.StartOnce(seconds * 1000);
    }
  }

  void Dismiss() {
    if (m_dismissed) return;
    m_dismissed = true;
    m_timer.Stop();
    s_toasts.erase(std::remove(s_toasts.begin(), s_toasts.end(), this),
                   s_toasts.end());
    Hide();
    CallAfter([this]() { Destroy(); });
    LayoutToasts();
  }

private:
  wxTimer m_timer;
  bool m_dismissed = false;
};

void LayoutToasts() {
  wxFrame* frame = top_frame::Get();
  if (!frame) return;
  wxSize cs = frame->GetClientSize();
  int gap = frame->GetCharWidth();
  int y = gap * 2;
  // Newest on top.
  for (auto it = s_toasts.rbegin(); it != s_toasts.rend(); ++it) {
    ToastWindow* t = *it;
    wxSize s = t->GetSize();
    t->SetPosition(wxPoint((cs.x - s.x) / 2, y));
    t->Raise();
    y += s.y + gap;
  }
}

}  // namespace

namespace toast {

void Show(const wxString& title, const wxString& message, Level level,
          int seconds) {
  wxFrame* frame = top_frame::Get();
  if (!frame) return;
  if (seconds <= 0)
    seconds = level == Level::kInfo ? 6 : level == Level::kWarning ? 12 : 0;
  if (!s_frame_hooked) {
    frame->Bind(wxEVT_SIZE, [](wxSizeEvent& e) {
      e.Skip();
      wxTheApp->CallAfter([]() { LayoutToasts(); });
    });
    s_frame_hooked = true;
  }
  // Keep the stack short: drop the oldest beyond four.
  while (s_toasts.size() >= 4) s_toasts.front()->Dismiss();
  auto* t = new ToastWindow(frame, title, message, level, seconds);
  s_toasts.push_back(t);
  t->Show();
  LayoutToasts();
}

bool CanReplaceMessageBox(wxWindow* parent, long style) {
  if (style & (wxYES_NO | wxCANCEL)) return false;  // asks a question
  wxFrame* frame = top_frame::Get();
  if (!frame || !frame->IsShown() || frame->IsIconized()) return false;
  if (parent && wxGetTopLevelParent(parent) != frame) return false;
  // A modal dialog is up: the toast would be hidden behind it.
  for (wxWindow* w : wxTopLevelWindows) {
    auto* d = dynamic_cast<wxDialog*>(w);
    if (d && d->IsModal()) return false;
  }
  return true;
}

Level LevelForStyle(long style) {
  if (style & wxICON_ERROR) return Level::kError;
  if (style & (wxICON_WARNING | wxICON_EXCLAMATION)) return Level::kWarning;
  return Level::kInfo;
}

}  // namespace toast
