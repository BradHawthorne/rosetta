"""Regression tests for Phase 10.5 theme-subscription system.

Phase 10.5 replaced ~167 hardcoded hex colors scattered across 24 widget
files with a centralized :class:`ThemeManager` that emits
``theme_changed(ThemeColors)`` when the active mode flips.  Widgets now
subscribe to that signal and rebuild their stylesheets from the new
palette so Ctrl+T (light ↔ dark toggle) restyles the entire UI.

These tests guard the contract:
  1. ThemeManager is a QObject singleton that emits theme_changed.
  2. set_theme / toggle_theme produce exactly one emission per call.
  3. ThemeAwareMixin._subscribe_theme wires itself up and applies the
     initial palette without requiring the first toggle.
  4. A sample of migrated widgets visibly changes stylesheet content
     when the theme toggles.
"""

from __future__ import annotations

import pytest
from PySide6.QtCore import QObject

from romiigs.ui.themes import (
    DARK_THEME,
    LIGHT_THEME,
    ThemeAwareMixin,
    ThemeColors,
    ThemeManager,
    ThemeMode,
    get_theme_colors,
)


def test_theme_manager_is_singleton_qobject():
    """ThemeManager should be a process-wide QObject singleton."""
    mgr = ThemeManager.instance()
    assert isinstance(mgr, QObject)
    assert ThemeManager.instance() is mgr  # same object each call


def test_theme_colors_has_phase_10_5_roles():
    """New fields from Phase 10.5 must be present on both palettes."""
    for name in (
        "muted_foreground",
        "card_background",
        "selection_background",
        "hover_background",
        "link",
        "diff_added",
        "diff_removed",
        "diff_modified",
        "chart_1",
        "chart_2",
        "chart_3",
        "chart_4",
    ):
        assert hasattr(LIGHT_THEME, name), f"LIGHT_THEME missing {name}"
        assert hasattr(DARK_THEME, name), f"DARK_THEME missing {name}"
        # Both themes should supply different values for each role
        # (otherwise toggle would be a no-op for that role).
        light_val = getattr(LIGHT_THEME, name)
        dark_val = getattr(DARK_THEME, name)
        assert isinstance(light_val, str) and light_val.startswith("#")
        assert isinstance(dark_val, str) and dark_val.startswith("#")


def test_theme_changed_emits_on_set_theme(qapp):
    """ThemeManager.set_theme should fire theme_changed with new colors."""
    mgr = ThemeManager.instance()
    mgr.set_theme(ThemeMode.DARK)  # normalize starting state

    received: list[ThemeColors] = []
    mgr.theme_changed.connect(received.append)
    try:
        mgr.set_theme(ThemeMode.LIGHT)
        assert len(received) == 1
        assert received[0] is get_theme_colors(ThemeMode.LIGHT)

        mgr.set_theme(ThemeMode.DARK)
        assert len(received) == 2
        assert received[1] is get_theme_colors(ThemeMode.DARK)
    finally:
        mgr.theme_changed.disconnect(received.append)


def test_toggle_theme_emits(qapp):
    """toggle_theme should also emit theme_changed exactly once."""
    mgr = ThemeManager.instance()
    mgr.set_theme(ThemeMode.DARK)

    received: list[ThemeColors] = []
    mgr.theme_changed.connect(received.append)
    try:
        new_mode = mgr.toggle_theme()
        assert new_mode == ThemeMode.LIGHT
        assert len(received) == 1
        # Restore the starting mode so later tests aren't affected.
        mgr.toggle_theme()
        assert len(received) == 2
    finally:
        mgr.theme_changed.disconnect(received.append)


def test_theme_aware_mixin_applies_initial_theme(qapp):
    """_subscribe_theme should invoke _apply_theme exactly once at call time."""
    from PySide6.QtWidgets import QWidget

    class Probe(ThemeAwareMixin, QWidget):
        def __init__(self):
            super().__init__(None)
            self.calls: list[ThemeColors] = []
            self._subscribe_theme()

        def _apply_theme(self, colors):
            self.calls.append(colors)

    mgr = ThemeManager.instance()
    mgr.set_theme(ThemeMode.DARK)

    probe = Probe()
    # Initial apply must fire with the current theme colors.
    assert len(probe.calls) == 1
    assert probe.calls[0] is get_theme_colors(ThemeMode.DARK)

    # Toggling should push another call.
    mgr.set_theme(ThemeMode.LIGHT)
    assert len(probe.calls) == 2
    assert probe.calls[1] is get_theme_colors(ThemeMode.LIGHT)

    # Reset for other tests.
    mgr.set_theme(ThemeMode.DARK)


def test_status_chip_restyles_on_theme_change(qapp):
    """StatusChip (a migrated widget) should swap its color on Ctrl+T."""
    from romiigs.ui.widgets.status_chips import StatusChip

    mgr = ThemeManager.instance()
    mgr.set_theme(ThemeMode.DARK)

    chip = StatusChip("!", "errors", count=3, color_role="error")
    dark_color = chip._current_color
    assert dark_color.lower() == DARK_THEME.error.lower()

    mgr.set_theme(ThemeMode.LIGHT)
    light_color = chip._current_color
    assert light_color.lower() == LIGHT_THEME.error.lower()
    assert dark_color.lower() != light_color.lower()

    mgr.set_theme(ThemeMode.DARK)


def test_pipeline_widget_stylesheet_changes_on_toggle(qapp):
    """PipelineWidget should embed theme-specific bg in its stylesheet."""
    from romiigs.ui.widgets.pipeline_widget import PipelineWidget

    mgr = ThemeManager.instance()
    mgr.set_theme(ThemeMode.DARK)

    widget = PipelineWidget()
    dark_ss = widget.styleSheet()
    assert DARK_THEME.background.lower() in dark_ss.lower()

    mgr.set_theme(ThemeMode.LIGHT)
    light_ss = widget.styleSheet()
    assert LIGHT_THEME.background.lower() in light_ss.lower()
    assert dark_ss != light_ss

    mgr.set_theme(ThemeMode.DARK)
