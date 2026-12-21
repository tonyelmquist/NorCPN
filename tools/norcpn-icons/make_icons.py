#!/usr/bin/env python3
"""Generate the NorCPN icon set into data/svg/MUI_flat.

One drawing language for every chrome icon: 24 px grid, 1.75 px round
strokes, no gradients or shading, one ink colour. There are deliberately
no _toggled or _rollover files: without them the style puts the icon on
the accent background when toggled and reuses it on hover, and dusk/night
dimming and the red night tint are applied to the bitmap at load time.

Run from the repository root:  python3 tools/norcpn-icons/make_icons.py
"""

import math
import re
import os

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "data", "svg",
                   "MUI_flat")

INK = "#E6EBF1"      # chrome text: icons sit on the dark rail and bars
MUTED = "#6B7684"    # disabled
PANEL = "#5C6B7A"    # icons drawn on dialog surfaces (light or dark)
ACCENT = "#3D8BFD"
STROKE = 1.75


def svg(body, ink=INK, size=24):
    # Every shape carries its own paint in a style attribute: wxSVG renders
    # presentation attributes with zero alpha (invisible in day mode).
    defaults = {"fill": "none", "stroke": ink, "stroke-width": str(STROKE),
                "stroke-linecap": "round", "stroke-linejoin": "round"}

    def paint(m):
        tag, attrs = m.group(1), m.group(2)
        style = dict(defaults)
        for k, v in re.findall(r'\s([a-z-]+)="([^"]*)"', attrs):
            if k in style:
                style[k] = v
        rest = re.sub(r'\s(fill|stroke|stroke-width|stroke-linecap|'
                      r'stroke-linejoin)="[^"]*"', "", attrs)
        css = ";".join(f"{k}:{v}" for k, v in style.items())
        return f'<{tag} style="{css}"{rest}'

    body = re.sub(r"<(path|circle|rect)((?:\s[^>]*?)?)(?=/?>)", paint, body)
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{size}" '
        f'height="{size}" viewBox="0 0 24 24">\n{body}\n</svg>\n')


def gear(teeth=8, r_out=9.2, r_in=7.0, hole=3.0):
    """A gear outline with flat-topped teeth, plus its axle hole."""
    pts = []
    step = 2 * math.pi / teeth
    half_top = step * 0.16
    half_root = step * 0.30
    for i in range(teeth):
        a = i * step - math.pi / 2
        for ang, r in ((a - half_root, r_in), (a - half_top, r_out),
                       (a + half_top, r_out), (a + half_root, r_in)):
            pts.append((12 + r * math.cos(ang), 12 + r * math.sin(ang)))
    d = "M" + " L".join(f"{x:.2f} {y:.2f}" for x, y in pts) + " Z"
    return f'<path d="{d}"/>\n<circle cx="12" cy="12" r="{hole}"/>'


def own_ship(fill="none", dy=0.0):
    return (f'<path fill="{fill}" d="M12 {3.5 + dy:.1f} L18 {19.5 + dy:.1f} '
            f'L12 {16 + dy:.1f} L6 {19.5 + dy:.1f} Z"/>')


MENU = '<path d="M4 6.5h16 M4 12h16 M4 17.5h16"/>'
SETTINGS = gear()
ROUTE = ('<circle cx="5.5" cy="18" r="2"/>'
         '<circle cx="12" cy="9.5" r="2"/>'
         '<circle cx="18.5" cy="5.5" r="2"/>'
         '<path d="M6.7 16.4 L10.8 11.1 M13.7 8.5 L16.8 6.6"/>'
         '<path d="M16 14.5v6 M13 17.5h6"/>')
ROUTE_MANAGER = ('<circle cx="5" cy="6.5" r="1.4"/>'
                 '<circle cx="5" cy="12" r="1.4"/>'
                 '<circle cx="5" cy="17.5" r="1.4"/>'
                 '<path d="M9.5 6.5h10.5 M9.5 12h10.5 M9.5 17.5h7"/>')
TRACK = ('<path d="M4 19.5 C9 19.5 7 12 12 12 S15.5 5 20 4.5"/>'
         '<circle cx="4" cy="19.5" r="1.6" fill="' + INK + '"/>')
COLOR_SCHEME = ('<circle cx="12" cy="12" r="8.5"/>'
                '<path stroke="none" fill="' + INK +
                '" d="M12 3.5 A8.5 8.5 0 0 1 12 20.5 Z"/>')
ZOOM_IN = ('<circle cx="10.5" cy="10.5" r="6.5"/>'
           '<path d="M15.3 15.3 L20 20 M10.5 7.8v5.4 M7.8 10.5h5.4"/>')
ZOOM_OUT = ('<circle cx="10.5" cy="10.5" r="6.5"/>'
            '<path d="M15.3 15.3 L20 20 M7.8 10.5h5.4"/>')
FOLLOW = own_ship()
FOLLOW_ACTIVE = own_ship(fill=ACCENT)
FOLLOW_AHEAD = (own_ship(fill=ACCENT, dy=2.5) +
                '<path d="M8.5 4.5 L12 1.8 L15.5 4.5"/>')
DASHBOARD = ('<path d="M4.2 17.5 A8.5 8.5 0 1 1 19.8 17.5"/>'
             '<path d="M12 14.5 L16 9.5"/>'
             '<circle cx="12" cy="14.5" r="1.3" fill="' + INK + '"/>'
             '<path d="M6.5 13.5h1 M12 7v1 M16.5 13.5h1"/>')
GRIB = ('<path d="M3 9h10.5a2.75 2.75 0 1 0 -2.75 -2.75"/>'
        '<path d="M3 13h15a3 3 0 1 1 -3 3"/>'
        '<path d="M3 17h6"/>')
HELP = ('<circle cx="12" cy="12" r="8.5"/>'
        '<path d="M9.6 9.6 A2.5 2.5 0 1 1 12 12.6 V13.8"/>'
        '<circle cx="12" cy="16.8" r="0.5" fill="' + INK + '"/>')
PRINT = ('<path d="M7 9V4h10v5"/>'
         '<rect x="3.5" y="9" width="17" height="7.5" rx="1.5"/>'
         '<path d="M7 14h10v6H7z"/>')
TRASH = ('<path d="M4 6.5h16 M9.5 6.5V4.5h5v2"/>'
         '<path d="M6 6.5l1 13h10l1-13"/>'
         '<path d="M10 10.5v5.5 M14 10.5v5.5"/>')
SCONFIG_1 = '<rect x="3" y="5" width="18" height="14" rx="1.5"/>'
SCONFIG_2 = SCONFIG_1 + '<path d="M12 5v14"/>'

# Options dialog sidebar (recoloured at run time).
SET_DISPLAY = '<path d="M3 5h18v14H3z M3 15l5-4 4 3 4-5 5 5"/>'
SET_CHARTS = '<path d="M3 6l6-3 6 3 6-3v15l-6 3-6-3-6 3z M9 3v15 M15 6v15"/>'
SET_CONNECTIONS = ('<path d="M9 7V3 M15 7V3 M7 7h10v4a5 5 0 0 1-10 0z '
                   'M12 16v5"/>')
SET_SHIPS = '<path d="M3 17h18l-3 4H6l-3-4z M12 3v12 M12 4l6 9h-6"/>'
SET_UI = '<path d="M3 4h18v12H3z M8 20h8 M12 16v4"/>'
SET_PLUGINS = ('<path d="M10 3h4v4h-4z M3 10h4v4H3z M17 10h4v4h-4z '
               'M10 17h4v4h-4z M12 7v10 M7 12h10"/>')

ICONS = {
    # Rail
    "MUI_menu": MENU,
    "MUI_settings": SETTINGS,
    "MUI_route": ROUTE,
    "MUI_RMD": ROUTE_MANAGER,
    "MUI_track": TRACK,
    "MUI_colorscheme": COLOR_SCHEME,
    # Built-in plugins shown on the rail
    "Dashboard": DASHBOARD,
    "GRIB": GRIB,
    # Chart corner bar
    "MUI_zoom-in": ZOOM_IN,
    "MUI_zoom-out": ZOOM_OUT,
    "MUI_follow": FOLLOW,
    "MUI_follow_active": FOLLOW_ACTIVE,
    "MUI_follow_ahead": FOLLOW_AHEAD,
    # Misc
    "MUI_help": HELP,
    "MUI_print": PRINT,
}

# Same art in another ink.
VARIANTS = {
    "MUI_settings_disabled": (SETTINGS, MUTED),
    "setting_gear": (SETTINGS, PANEL),
    "trash_bin": (TRASH, PANEL),
    "MUI_Sconfig_1": (SCONFIG_1, PANEL),
    "MUI_Sconfig_2": (SCONFIG_2, PANEL),
    "settings_display": (SET_DISPLAY, PANEL),
    "settings_charts": (SET_CHARTS, PANEL),
    "settings_connections": (SET_CONNECTIONS, PANEL),
    "settings_ships": (SET_SHIPS, PANEL),
    "settings_ui": (SET_UI, PANEL),
    "settings_plugins": (SET_PLUGINS, PANEL),
}


def main():
    out = os.path.normpath(OUT)
    for name, body in ICONS.items():
        with open(os.path.join(out, name + ".svg"), "w") as f:
            f.write(svg(body))
    for name, (body, ink) in VARIANTS.items():
        with open(os.path.join(out, name + ".svg"), "w") as f:
            f.write(svg(body.replace(INK, ink), ink=ink))
    print(f"wrote {len(ICONS) + len(VARIANTS)} icons to {out}")


if __name__ == "__main__":
    main()
