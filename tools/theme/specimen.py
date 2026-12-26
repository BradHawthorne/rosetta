"""
The widget specimen ("widget zoo") the previewer renders — DATA ONLY.

This is the visual form of the WIDGET_COVERAGE_MATRIX: every scene lists the widgets +
states that must look right under a theme.  Renderers consume it; the matrix audit and
the previewer share this single source of truth.

Tier 1 = GS/OS standard controls (compatibility-critical).
Tier 2 = OS 8/9 value-add controls (new control types for future programmers).
"""

# (kind, label, options)
SCENES = {
    "Dialog": [
        ("window",      "Untitled",                       {"closebox": True}),
        ("statictext",  "Save changes before closing?",   {}),
        ("button",      "Save",                           {"variant": "default"}),
        ("button",      "Cancel",                         {"variant": "round"}),
        ("button",      "Don't Save",                     {"variant": "round"}),
        ("checkbox",    "Apply to all documents",         {"value": 1}),
        ("radio",       "Replace",                        {"value": 1}),
        ("radio",       "Keep both",                      {"value": 0}),
        ("popup",       "Format:  Standard",              {}),
        ("thermometer", "Copying…",                       {"value": 62, "max": 100}),
        ("groupbox",    "Options",                        {}),
        ("scrollbar",   "",                               {"orient": "v"}),
    ],
    "Finder window": [
        ("window",      "Hard Disk",                     {"closebox": True, "zoombox": True, "grow": True}),
        ("menubar",     "     File   Edit   View   Label   Special", {}),
        ("listbox",     "",                               {}),
        ("scrollbar",   "",                               {"orient": "v"}),
        ("scrollbar",   "",                               {"orient": "h"}),
    ],
    "Tier-2 widgets": [
        ("tab",         "General / Sounds / Options",     {"front": 0}),
        ("slider",      "",                               {"value": 60, "max": 100, "orient": "h"}),
        ("progressbar", "",                               {"value": 45, "max": 100}),
        ("disclosure",  "closed / open",                  {}),
        ("slider",      "",                               {"value": 40, "max": 100, "orient": "v"}),
        ("progressbar_indeterminate", "",                 {}),
    ],
    "Tier-2 extras": [
        ("windowheader", "Window Header",                 {}),
        ("listheader",   "Name / Size / Kind",            {}),
        ("bevelbutton",  "Bevel",                         {"state": "normal"}),
        ("bevelbutton",  "Bevel",                         {"state": "pressed"}),
        ("littlearrows", "",                              {}),
        ("imagewell",    "",                              {}),
        ("placard",      "Placard: 42 items",             {}),
    ],
    # Pull-down menu compositor (the menu-art compositor): menu bar + procedural vs skinned pull-downs.
    # Scene key contains "menuart" so the real renderer dispatches scene_menu.
    "Menus (menuart)": [
        ("menubar",  "File / Edit / View / Special",      {}),
        ("menu",     "Undo / Cut / Copy / Paste",         {"selected": 4}),
    ],
    # Scheme-ART compositor scenes — the scene name carries the dispatch token (winart/scrollart/…)
    # so the real renderer routes to scene_<x>_art, which composites the theme's genuine sprite art.
    "Window art (winart)": [
        ("window",   "Hard Disk",   {"closebox": True, "zoombox": True, "grow": True}),
    ],
    "Scrollbars (scrollart)": [
        ("scrollbar", "", {"orient": "v"}),
        ("scrollbar", "", {"orient": "h"}),
    ],
    "Controls (controlart)": [
        ("checkbox", "Checkbox", {"value": 1}),
        ("radio",    "Radio",    {"value": 1}),
        ("disclosure", "Disclosure", {}),
    ],
    "Tabs (tabart)": [
        ("tab", "General / Sounds / Network / Options", {"front": 0}),
    ],
    "Sliders+Progress (tier2art)": [
        ("slider",      "", {"value": 60, "max": 100, "orient": "h"}),
        ("progressbar", "", {"value": 65, "max": 100}),
    ],
    "Default ring (ringart)": [
        ("button", "OK", {"variant": "default"}),
    ],
}

# Tier-1 catalog (must cover for compatibility).  Used by `theme validate` for coverage.
TIER1 = [
    "button", "checkbox", "radio", "scrollbar", "growbox", "statictext",
    "editline", "popup", "listbox", "picture", "iconbutton", "thermometer",
    "window", "titlebar", "closebox", "zoombox", "menubar", "menu", "menuitem",
    "alert", "cursor",
]

# Tier-2 value-add (new GS/OS control types; opt-in).  Rendered when the engine supports them.
TIER2 = [
    "tab", "slider", "disclosure", "bevelbutton", "progressbar_indeterminate",
    "placard", "windowheader", "separator", "imagewell", "littlearrows", "focusring",
]

STATES = ["active", "inactive", "pressed", "disabled"]
DEPTHS = [8, 16, 24]
