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
 * Implement welcome_tour.h.
 */

#include <cstdlib>
#include <functional>
#include <vector>

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include "model/idents.h"

#include "chartdb.h"
#include "navutil.h"
#include "ui_theme.h"
#include "welcome_tour.h"

using ui_theme::Color;

namespace {

const char* const kShownKey = "/Settings/NorCPNWelcomeTourShown";

struct Card {
  wxString title;
  wxString body;
  wxString action;  ///< Optional button label
  int action_id;    ///< Menu id posted to the frame
};

wxString Cmd(const wxString& key) {
#ifdef __WXOSX__
  return wxString::FromUTF8("\xE2\x8C\x98") + key;  // ⌘
#else
  return "Ctrl-" + key;
#endif
}

std::vector<Card> MakeCards() {
  std::vector<Card> c;
  c.push_back({_("Welcome aboard"),
               _("This quick tour shows what is new in this chart plotter's "
                 "layout. It takes under a minute; you can leave it at any "
                 "time and reopen it from Help."),
               "", 0});
  c.push_back(
      {_("Tools on the left, MOB at the bottom"),
       _("Your everyday tools live in the rail on the left edge. The red MOB "
         "button at its foot drops a Man Overboard mark and starts "
         "navigating back to it, in one tap. Keyboard: Ctrl-Space."),
       "", 0});
  c.push_back({_("Find any command"),
               wxString::Format(
                   _("Press %s to open the command palette and type what you "
                     "want: \"night\", \"route manager\", \"ais list\"... "
                     "Settings has a search box too."),
                   Cmd("K")),
               _("Try it"), ID_MENU_COMMAND_PALETTE});
  c.push_back(
      {_("Double-click to inspect"),
       _("Double-click a route, mark, track or AIS target to open it in the "
         "panel on the right: rename it, see legs, distances and CPA, and "
         "act on it without a pop-up dialog."),
       "", 0});
  c.push_back({_("Protect your night vision"),
               _("F5 cycles Day, Dusk and Night. At night the whole screen, "
                 "including dialogs, routes and icons, turns dim red."),
               _("Switch scheme"), ID_MENU_UI_COLSCHEME});
  bool no_charts = !ChartData || ChartData->GetChartTableEntries() == 0;
  if (no_charts)
    c.push_back({_("Add charts"),
                 _("No charts are installed yet, so you only see the world "
                   "basemap. Add a chart folder, or download free charts "
                   "with the Chart Downloader in Settings › Charts."),
                 _("Open chart settings"), ID_MENU_SETTINGS_CHARTS});
  else
    c.push_back({_("You are ready"),
                 _("Messages now appear as small notices at the top of the "
                   "chart instead of blocking it. Fair winds!"),
                 "", 0});
  return c;
}

class TourCard : public wxDialog {
public:
  explicit TourCard(wxWindow* frame)
      : wxDialog(frame, wxID_ANY, _("Welcome"), wxDefaultPosition,
                 wxDefaultSize, wxCAPTION | wxCLOSE_BOX | wxFRAME_FLOAT_ON_PARENT),
        m_frame(frame),
        m_cards(MakeCards()) {
    const int pad = GetCharWidth() * 2;
    auto* root = new wxBoxSizer(wxVERTICAL);
    m_step = new wxStaticText(this, wxID_ANY, "");
    m_step->SetFont(GetFont().Bold().Scaled(0.85f));
    root->Add(m_step, 0, wxLEFT | wxRIGHT | wxTOP, pad);
    m_title = new wxStaticText(this, wxID_ANY, "");
    m_title->SetFont(GetFont().Bold().Scaled(1.45f));
    root->Add(m_title, 0, wxLEFT | wxRIGHT | wxTOP, pad);
    m_body = new wxStaticText(this, wxID_ANY, "");
    root->Add(m_body, 0, wxLEFT | wxRIGHT | wxTOP, pad);
    m_action = new wxButton(this, wxID_ANY, "x");
    root->Add(m_action, 0, wxLEFT | wxTOP, pad);

    auto* nav = new wxBoxSizer(wxHORIZONTAL);
    m_skip = new wxButton(this, wxID_ANY, _("Skip tour"), wxDefaultPosition,
                          wxDefaultSize, wxBORDER_NONE);
    nav->Add(m_skip, 0, wxALIGN_CENTER_VERTICAL);
    nav->AddStretchSpacer();
    m_back = new wxButton(this, wxID_ANY, _("Back"));
    nav->Add(m_back, 0, wxRIGHT, GetCharWidth());
    m_next = new wxButton(this, wxID_ANY, _("Next"));
    m_next->SetDefault();
    nav->Add(m_next, 0);
    root->Add(nav, 0, wxEXPAND | wxALL, pad);
    SetSizer(root);

    m_skip->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Close(); });
    m_back->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Go(m_index - 1); });
    m_next->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
      if (m_index + 1 < (int)m_cards.size())
        Go(m_index + 1);
      else
        Close();
    });
    m_action->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
      int id = m_cards[m_index].action_id;
      wxCommandEvent ev(wxEVT_MENU, id);
      wxPostEvent(m_frame, ev);
      if (id == ID_MENU_SETTINGS_CHARTS) Close();  // settings takes over
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) { Destroy(); });
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& e) {
      if (e.GetKeyCode() == WXK_ESCAPE)
        Close();
      else
        e.Skip();
    });
    Go(0);
  }

private:
  void Go(int i) {
    if (i < 0 || i >= (int)m_cards.size()) return;
    m_index = i;
    const Card& c = m_cards[i];
    const int width = GetCharWidth() * 52;
    m_step->SetLabel(wxString::Format(_("%d of %d"), i + 1,
                                      (int)m_cards.size()));
    m_title->SetLabel(c.title);
    m_body->SetLabel(c.body);
    m_body->Wrap(width);
    m_action->SetLabel(c.action);
    m_action->Show(!c.action.IsEmpty());
    m_back->Enable(i > 0);
    m_next->SetLabel(i + 1 < (int)m_cards.size() ? _("Next") : _("Done"));
    Theme();
    GetSizer()->SetMinSize(wxSize(width + GetCharWidth() * 4, -1));
    Fit();
    // Bottom-centre of the main window, clear of the chart's middle.
    wxRect fr = m_frame->GetScreenRect();
    wxSize s = GetSize();
    SetPosition(wxPoint(fr.x + (fr.width - s.x) / 2,
                        fr.GetBottom() - s.y - fr.height / 8));
    // Return should always advance, never trigger "Skip tour".
    m_next->SetFocus();
  }

  void Theme() {
    ui_theme::Apply(this);
    m_step->SetForegroundColour(ui_theme::Get(Color::Accent));
    m_title->SetForegroundColour(ui_theme::Get(Color::Text));
    m_body->SetForegroundColour(ui_theme::Get(Color::Text));
    m_skip->SetForegroundColour(ui_theme::Get(Color::TextMuted));
  }

  wxWindow* m_frame;
  std::vector<Card> m_cards;
  int m_index = 0;
  wxStaticText *m_step, *m_title, *m_body;
  wxButton *m_action, *m_skip, *m_back, *m_next;
};

}  // namespace

namespace welcome_tour {

void Show(wxWindow* frame) {
  if (!frame) return;
  if (pConfig) {
    pConfig->Write(kShownKey, true);
    pConfig->Flush();
  }
  auto* card = new TourCard(frame);
  card->Show();
}

void MaybeShowOnStartup(wxWindow* frame) {
  if (getenv("NORCPN_NO_TOUR")) return;  // headless screenshot runs
  bool shown = false;
  if (pConfig) pConfig->Read(kShownKey, &shown, false);
  if (!shown) Show(frame);
}

}  // namespace welcome_tour
