/**************************************************************************
 *   Copyright (C) 2026 by the OpenCPN development team                    *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, see <https://www.gnu.org/licenses/>. *
 **************************************************************************/

/**
 * \file
 *
 * Implement ui_theme.h -- semantic UI colour tokens.
 */

#include "ui_theme.h"

#include <fstream>
#include <string>

#include <wx/checkbox.h>
#include <wx/listbox.h>
#include <wx/panel.h>
#include <wx/radiobut.h>
#include <wx/scrolwin.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/vlbox.h>

#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

#include "color_handler.h"
#include "user_colors.h"
#include "model/config_vars.h"
#include "ocpn_platform.h"

namespace ui_theme {

namespace {

const char* TableName(Color role) {
  switch (role) {
    case Color::Surface:
      return "UISUR";
    case Color::SurfaceRaised:
      return "UISRA";
    case Color::Text:
      return "UITXT";
    case Color::TextMuted:
      return "UITXM";
    case Color::Border:
      return "UIBRD";
    case Color::Accent:
      return "UIACC";
    case Color::OnAccent:
      return "UIONA";
    case Color::Danger:
      return "UIDNG";
    case Color::Warning:
      return "UIWRN";
    case Color::Safe:
      return "UISUC";
    case Color::Highlight:
      return "UIHLT";
    case Color::Selection:
      return "UISEL";
    case Color::Chrome:
      return "UICHR";
    case Color::ChromeText:
      return "UICHT";
    case Color::ChromeMuted:
      return "UICHM";
    case Color::ChromeActive:
      return "UICHA";
    case Color::ChromeBorder:
      return "UICHB";
  }
  return "UITXT";
}

void ApplyRecursive(wxWindow* win) {
  const wxColour surface = Get(Color::Surface);
  const wxColour raised = Get(Color::SurfaceRaised);
  const wxColour text = Get(Color::Text);
  for (wxWindow* child : win->GetChildren()) {
    if (dynamic_cast<wxVListBox*>(child) || dynamic_cast<wxListBox*>(child) ||
        dynamic_cast<wxTextCtrl*>(child)) {
      child->SetBackgroundColour(raised);
      child->SetForegroundColour(text);
    } else if (dynamic_cast<wxStaticText*>(child) ||
               dynamic_cast<wxCheckBox*>(child) ||
               dynamic_cast<wxRadioButton*>(child)) {
      child->SetForegroundColour(text);
    } else if (dynamic_cast<wxPanel*>(child) ||
               dynamic_cast<wxScrolledWindow*>(child)) {
      child->SetBackgroundColour(surface);
      child->SetForegroundColour(text);
    }
    ApplyRecursive(child);
  }
}

}  // namespace

wxColour Get(Color role) { return GetGlobalColor(TableName(role)); }

bool IsTouch() { return g_btouch; }

int TouchTarget() {
  double dpmm = g_Platform ? g_Platform->GetDisplayDPmm() : 4.0;
  return int(dpmm * (IsTouch() ? 10.0 : 7.0));
}

double TouchScale() { return IsTouch() ? 1.2 : 1.0; }

bool DetectTouchscreen() {
#if defined(__linux__) && !defined(__ANDROID__)
  std::ifstream in("/proc/bus/input/devices");
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("N: Name=", 0) != 0) continue;
    std::string name = line;
    for (auto& ch : name) ch = std::tolower(static_cast<unsigned char>(ch));
    if (name.find("touch") != std::string::npos ||
        name.find("ft5406") != std::string::npos ||
        name.find("raspberrypi-ts") != std::string::npos ||
        name.find("goodix") != std::string::npos ||
        name.find("ilitek") != std::string::npos)
      return true;
  }
#endif
  return false;
}

wxColour NightTint(const wxColour& c) {
  if (!IsNight() || !c.IsOk()) return c;
  double lum = (0.30 * c.Red() + 0.59 * c.Green() + 0.11 * c.Blue()) / 255.0;
  double f = 0.45 + 0.55 * lum;
  wxColour t = Get(Color::ChromeText);
  return wxColour(t.Red() * f, t.Green() * f, t.Blue() * f, c.Alpha());
}

bool IsDark() {
  ColorScheme cs = user_colors::GetColorScheme();
  return cs == GLOBAL_COLOR_SCHEME_DUSK || cs == GLOBAL_COLOR_SCHEME_NIGHT ||
         cs == GLOBAL_COLOR_SCHEME_NIGHT_HICON;
}

bool IsNight() {
  ColorScheme cs = user_colors::GetColorScheme();
  return cs == GLOBAL_COLOR_SCHEME_NIGHT ||
         cs == GLOBAL_COLOR_SCHEME_NIGHT_HICON;
}

#ifdef __WXGTK__
namespace {

std::string Css(Color role) {
  wxColour c = Get(role);
  return "rgb(" + std::to_string(c.Red()) + "," + std::to_string(c.Green()) +
         "," + std::to_string(c.Blue()) + ")";
}

/**
 * Night stylesheet for native GTK widgets. GTK's dark theme variant is still
 * grey and white; at night every native widget must be dim red on black.
 */
std::string NightCss() {
  const std::string surface = Css(Color::Surface);
  const std::string raised = Css(Color::SurfaceRaised);
  const std::string text = Css(Color::Text);
  const std::string muted = Css(Color::TextMuted);
  const std::string border = Css(Color::Border);
  const std::string accent = Css(Color::Accent);
  const std::string on_accent = Css(Color::OnAccent);
  return "* { color: " + text + "; caret-color: " + text +
         "; -gtk-icon-shadow: none; text-shadow: none; }\n"
         "window, dialog, notebook, notebook > header, notebook > stack,"
         " scrolledwindow, viewport, frame, menubar, menu, .menu, popover,"
         " tooltip, tooltip * { background-color: " + surface +
         "; background-image: none; }\n"
         "entry, textview, textview text, treeview, list, row, spinbutton,"
         " button, combobox button, check, radio, scale trough,"
         " scrollbar, scrollbar slider { background-color: " + raised +
         "; background-image: none; border-color: " + border +
         "; box-shadow: none; outline-color: " + border + "; }\n"
         "*:disabled, *:disabled label { color: " + muted + "; }\n"
         "*:selected, *:selected:focus, row:selected, menuitem:hover,"
         " check:checked, radio:checked { background-color: " + accent +
         "; color: " + on_accent + "; }\n"
         "notebook > header tab:checked { box-shadow: inset 0 -3px " + accent +
         "; }\n";
}

GtkCssProvider* night_provider = nullptr;

}  // namespace
#endif

void ApplyPlatformScheme(ColorScheme cs) {
#ifdef __WXGTK__
  gboolean dark =
      (cs == GLOBAL_COLOR_SCHEME_DUSK || cs == GLOBAL_COLOR_SCHEME_NIGHT ||
       cs == GLOBAL_COLOR_SCHEME_NIGHT_HICON)
          ? TRUE
          : FALSE;
  if (GtkSettings* settings = gtk_settings_get_default())
    g_object_set(settings, "gtk-application-prefer-dark-theme", dark,
                 nullptr);

  GdkScreen* screen = gdk_screen_get_default();
  if (!screen) return;
  if (night_provider) {
    gtk_style_context_remove_provider_for_screen(
        screen, GTK_STYLE_PROVIDER(night_provider));
    g_object_unref(night_provider);
    night_provider = nullptr;
  }
  bool night = cs == GLOBAL_COLOR_SCHEME_NIGHT ||
               cs == GLOBAL_COLOR_SCHEME_NIGHT_HICON;
  if (night) {
    night_provider = gtk_css_provider_new();
    std::string css = NightCss();
    gtk_css_provider_load_from_data(night_provider, css.c_str(), -1, nullptr);
    gtk_style_context_add_provider_for_screen(
        screen, GTK_STYLE_PROVIDER(night_provider),
        GTK_STYLE_PROVIDER_PRIORITY_USER);
  }
#else
  (void)cs;
#endif
}

void Apply(wxWindow* root) {
  if (!root) return;
  root->SetBackgroundColour(Get(Color::Surface));
  root->SetForegroundColour(Get(Color::Text));
  ApplyRecursive(root);
  root->Refresh();
}

}  // namespace ui_theme
