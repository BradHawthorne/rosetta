"""Canonical region-type colour table.

The ``RegionLegendWidget`` that once lived here was orphaned (never placed
in any tab) and was removed in the Phase-3 coherency pass.  The
``REGION_COLORS`` mapping below is still a live dependency — it is the
shared colour source for the memory-map overlay (``memory_map/map_widget``)
and the hex view's region tinting (``editor/hex_view``) — so it stays.
"""

from PySide6.QtGui import QColor

from ...core.region_map import RegionType


# Canonical colour for each region type — matches memory-map overlay
REGION_COLORS: dict[RegionType, QColor] = {
    RegionType.CODE:            QColor(60, 100, 200),    # blue
    RegionType.DATA_BYTE:       QColor(60, 160, 80),     # green
    RegionType.DATA_WORD:       QColor(80, 180, 100),    # light green
    RegionType.DATA_LONG:       QColor(50, 140, 70),     # dark green
    RegionType.DATA_DWORD:      QColor(70, 150, 90),     # mid green
    RegionType.STRING_ASCII:    QColor(200, 200, 60),    # yellow
    RegionType.STRING_HIGH:     QColor(220, 210, 50),    # bright yellow
    RegionType.STRING_PASCAL:   QColor(190, 180, 50),    # olive
    RegionType.STRING_C:        QColor(210, 190, 40),    # gold
    RegionType.TABLE_JUMP:      QColor(220, 140, 40),    # orange
    RegionType.TABLE_DISPATCH:  QColor(230, 150, 50),    # light orange
    RegionType.TABLE_DATA:      QColor(200, 130, 50),    # dark orange
    RegionType.POINTER:         QColor(60, 200, 200),    # cyan
    RegionType.POINTER_TABLE:   QColor(80, 220, 220),    # light cyan
    RegionType.STRUCTURE:       QColor(160, 80, 200),    # purple
    RegionType.FILL:            QColor(100, 100, 100),   # grey
    RegionType.HEADER:          QColor(180, 100, 60),    # brown
    RegionType.VECTOR:          QColor(200, 50, 50),     # red
    RegionType.UNKNOWN:         QColor(50, 50, 50),      # dark grey
}
