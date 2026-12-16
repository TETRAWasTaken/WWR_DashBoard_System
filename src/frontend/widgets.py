"""Custom PySide6 motorsport cluster widgets for the 800x480 WWR dashboard."""

import math
from typing import Dict, List, Optional, Tuple

from PySide6.QtCore import QPointF, QRectF, Qt
from PySide6.QtGui import (
    QBrush,
    QColor,
    QFont,
    QLinearGradient,
    QPainter,
    QPainterPath,
    QPen,
    QPixmap,
    QPolygonF,
)
from PySide6.QtWidgets import QSizePolicy, QWidget

from src.shared.config import MAX_RPM as SHARED_MAX_RPM
from src.shared.config import REDLINE_RPM as SHARED_REDLINE_RPM
from src.shared.config import SHIFT_RPM as SHARED_SHIFT_RPM

# 7-segment bitmask mapping:
#   0: top, 1: top-right, 2: bottom-right, 3: bottom,
#   4: bottom-left, 5: top-left, 6: middle
_SEGMENT_MAP: Dict[str, Tuple[int, ...]] = {
    "0": (0, 1, 2, 3, 4, 5),
    "1": (1, 2),
    "2": (0, 1, 6, 4, 3),
    "3": (0, 1, 6, 2, 3),
    "4": (5, 6, 1, 2),
    "5": (0, 5, 6, 2, 3),
    "6": (0, 5, 6, 4, 2, 3),
    "7": (0, 1, 2),
    "8": (0, 1, 2, 3, 4, 5, 6),
    "9": (0, 1, 2, 3, 5, 6),
    "-": (6,),
    "N": (4, 5, 0, 1, 2),
    "E": (0, 5, 6, 4, 3),
    "R": (4, 5, 0, 1, 6),
    "L": (5, 4, 3),
}


def _make_ui_font(point_size: int, bold: bool = True) -> QFont:
    """Return a clean sans-serif font that resolves on both Windows and Linux/RPi."""
    font = QFont()
    font.setStyleHint(QFont.SansSerif)
    font.setPointSize(point_size)
    font.setWeight(QFont.Bold if bold else QFont.Normal)
    return font


def _build_segment_polygon(seg_idx: int, x: float, y: float, w: float, h: float, t: float) -> QPolygonF:
    """Return a mitered chamfered octagonal polygon with zero corner overshoot."""
    half_h = h * 0.5
    ht = t * 0.5
    gap = max(1.0, t * 0.14)

    if seg_idx == 0:  # top horizontal
        return QPolygonF([
            QPointF(x + ht + gap, y + ht),
            QPointF(x + t + gap, y),
            QPointF(x + w - t - gap, y),
            QPointF(x + w - ht - gap, y + ht),
            QPointF(x + w - t - gap, y + t),
            QPointF(x + t + gap, y + t),
        ])
    if seg_idx == 3:  # bottom horizontal
        by = y + h - t
        return QPolygonF([
            QPointF(x + ht + gap, by + ht),
            QPointF(x + t + gap, by),
            QPointF(x + w - t - gap, by),
            QPointF(x + w - ht - gap, by + ht),
            QPointF(x + w - t - gap, y + h),
            QPointF(x + t + gap, y + h),
        ])
    if seg_idx == 6:  # middle horizontal
        my = y + half_h
        return QPolygonF([
            QPointF(x + ht + gap, my),
            QPointF(x + t + gap, my - ht),
            QPointF(x + w - t - gap, my - ht),
            QPointF(x + w - ht - gap, my),
            QPointF(x + w - t - gap, my + ht),
            QPointF(x + t + gap, my + ht),
        ])
    if seg_idx == 5:  # top-left vertical
        return QPolygonF([
            QPointF(x + ht, y + ht + gap),
            QPointF(x + t, y + t + gap),
            QPointF(x + t, y + half_h - ht - gap),
            QPointF(x + ht, y + half_h - gap * 0.6),
            QPointF(x, y + half_h - ht - gap),
            QPointF(x, y + t + gap),
        ])
    if seg_idx == 1:  # top-right vertical
        rx = x + w - t
        return QPolygonF([
            QPointF(rx + ht, y + ht + gap),
            QPointF(x + w, y + t + gap),
            QPointF(x + w, y + half_h - ht - gap),
            QPointF(rx + ht, y + half_h - gap * 0.6),
            QPointF(rx, y + half_h - ht - gap),
            QPointF(rx, y + t + gap),
        ])
    if seg_idx == 4:  # bottom-left vertical
        return QPolygonF([
            QPointF(x + ht, y + half_h + gap * 0.6),
            QPointF(x + t, y + half_h + ht + gap),
            QPointF(x + t, y + h - t - gap),
            QPointF(x + ht, y + h - ht - gap),
            QPointF(x, y + h - t - gap),
            QPointF(x, y + half_h + ht + gap),
        ])
    # seg_idx == 2: bottom-right vertical
    rx = x + w - t
    return QPolygonF([
        QPointF(rx + ht, y + half_h + gap * 0.6),
        QPointF(x + w, y + half_h + ht + gap),
        QPointF(x + w, y + h - t - gap),
        QPointF(rx + ht, y + h - ht - gap),
        QPointF(rx, y + h - t - gap),
        QPointF(rx, y + half_h + ht + gap),
    ])


def draw_vector_digits(
    painter: QPainter,
    rect: QRectF,
    text: str,
    color: QColor,
    align: Qt.AlignmentFlag = Qt.AlignCenter,
    thickness_ratio: float = 0.16,
    dim_inactive: Optional[QColor] = None,
) -> None:
    """Render chamfered geometric motorsport digits inside `rect`."""
    if not text:
        return

    h = rect.height()
    char_w = h * 0.56
    dot_w = h * 0.18
    spacing = h * 0.12
    t = max(2.0, char_w * thickness_ratio * 1.45)

    widths: List[float] = []
    for ch in text:
        widths.append(dot_w if ch == "." else char_w)
    total_w = sum(widths) + spacing * max(0, len(text) - 1)

    if total_w > rect.width() and total_w > 0:
        scale = rect.width() / total_w
        h *= scale
        char_w *= scale
        dot_w *= scale
        spacing *= scale
        t = max(1.6, t * scale)
        widths = [dot_w if ch == "." else char_w for ch in text]
        total_w = sum(widths) + spacing * max(0, len(text) - 1)

    y = rect.top() + (rect.height() - h) * 0.5
    if align & Qt.AlignRight:
        cx = rect.right() - total_w
    elif align & Qt.AlignLeft:
        cx = rect.left()
    else:
        cx = rect.left() + (rect.width() - total_w) * 0.5

    painter.save()
    painter.setRenderHint(QPainter.Antialiasing, True)
    painter.setPen(Qt.NoPen)

    for ch, cw in zip(text, widths):
        if ch == ".":
            painter.setBrush(QBrush(color))
            dot_size = max(2.5, t * 0.95)
            painter.drawRect(QRectF(cx + (cw - dot_size) * 0.5, y + h - dot_size, dot_size, dot_size))
        else:
            active_segs = _SEGMENT_MAP.get(ch.upper())
            if active_segs is not None:
                if dim_inactive is not None:
                    painter.setBrush(QBrush(dim_inactive))
                    for seg_idx in range(7):
                        if seg_idx not in active_segs:
                            painter.drawPolygon(_build_segment_polygon(seg_idx, cx, y, cw, h, t))
                painter.setBrush(QBrush(color))
                for seg_idx in active_segs:
                    painter.drawPolygon(_build_segment_polygon(seg_idx, cx, y, cw, h, t))
            else:
                painter.setPen(color)
                painter.setFont(_make_ui_font(max(8, int(h * 0.65))))
                painter.drawText(QRectF(cx, y, cw, h), Qt.AlignCenter, ch)
                painter.setPen(Qt.NoPen)
        cx += cw + spacing

    painter.restore()


def _lerp_pt(a: QPointF, b: QPointF, t: float) -> QPointF:
    return QPointF(a.x() + (b.x() - a.x()) * t, a.y() + (b.y() - a.y()) * t)


def _cubic_pt(p0: QPointF, p1: QPointF, p2: QPointF, p3: QPointF, t: float) -> QPointF:
    u = 1.0 - t
    return QPointF(
        u**3 * p0.x() + 3 * u**2 * t * p1.x() + 3 * u * t**2 * p2.x() + t**3 * p3.x(),
        u**3 * p0.y() + 3 * u**2 * t * p1.y() + 3 * u * t**2 * p2.y() + t**3 * p3.y(),
    )


class TrackClusterWidget(QWidget):
    """800x480 C8-inspired motorsport digital telemetry cluster."""

    MAX_RPM = float(SHARED_MAX_RPM)
    REDLINE_RPM = float(SHARED_REDLINE_RPM)
    SHIFT_RPM = float(SHARED_SHIFT_RPM)
    NUM_SEGMENTS = 18  # 500 RPM per segment so redline starts cleanly at 7500 RPM

    def __init__(self, logo_pixmap: Optional[QPixmap] = None, parent=None):
        super().__init__(parent)
        self.setFixedSize(800, 480)
        self.setSizePolicy(QSizePolicy.Fixed, QSizePolicy.Fixed)

        self._logo_pixmap = logo_pixmap
        self._rpm: float = 0.0
        self._gear: str = "N"
        self._coolant: Optional[float] = None
        self._exhaust_temp: Optional[float] = None
        self._fuel: float = 100.0
        self._lambda: float = 1.0
        self._low_fuel: bool = False
        self._is_calibrating: bool = False
        self._shift_flash_on: bool = False

        self._build_tach_geometry()

    def set_logo_pixmap(self, pixmap: Optional[QPixmap]) -> None:
        self._logo_pixmap = pixmap
        self.update()

    def set_shift_flash(self, flash_on: bool) -> None:
        if self._shift_flash_on != flash_on:
            self._shift_flash_on = flash_on
            self.update()

    def set_state(
        self,
        *,
        rpm: float,
        gear: str,
        coolant: Optional[float],
        exhaust_temp: Optional[float],
        fuel: float,
        lambda_val: float,
        low_fuel: bool,
        is_calibrating: bool,
    ) -> None:
        self._rpm = max(0.0, min(self.MAX_RPM, float(rpm)))
        self._gear = str(gear)
        self._coolant = coolant
        self._exhaust_temp = exhaust_temp
        self._fuel = max(0.0, min(100.0, float(fuel)))
        self._lambda = max(0.5, min(2.0, float(lambda_val)))
        self._low_fuel = bool(low_fuel)
        self._is_calibrating = bool(is_calibrating)
        self.update()

    def _build_tach_geometry(self) -> None:
        """Precompute the hockey-stick tachometer spine and 18 segment polygons."""
        # Spine parameterized over u in [0, 1]:
        #   0.00..0.24: diagonal slope (0..2.16k)
        #   0.24..0.34: smooth shoulder curve (2.16k..3.06k)
        #   0.34..1.00: horizontal bar (3.06k..9.0k)
        p_start = QPointF(30.0, 446.0)
        p_slope_end = QPointF(186.0, 134.0)
        p_c1 = QPointF(214.0, 86.0)
        p_c2 = QPointF(248.0, 82.0)
        p_horiz_start = QPointF(286.0, 82.0)
        p_horiz_end = QPointF(624.0, 82.0)

        samples = 300
        spine: List[QPointF] = []
        lengths: List[float] = [0.0]

        def eval_raw(u: float) -> QPointF:
            if u < 0.24:
                return _lerp_pt(p_start, p_slope_end, u / 0.24)
            if u < 0.34:
                return _cubic_pt(p_slope_end, p_c1, p_c2, p_horiz_start, (u - 0.24) / 0.10)
            return _lerp_pt(p_horiz_start, p_horiz_end, (u - 0.34) / 0.66)

        for i in range(samples + 1):
            pt = eval_raw(i / samples)
            spine.append(pt)
            if i > 0:
                dx = pt.x() - spine[i - 1].x()
                dy = pt.y() - spine[i - 1].y()
                lengths.append(lengths[-1] + math.hypot(dx, dy))

        total_len = lengths[-1]

        def point_at_s(s_norm: float) -> Tuple[QPointF, QPointF]:
            target = max(0.0, min(1.0, s_norm)) * total_len
            idx = 1
            while idx < len(lengths) - 1 and lengths[idx] < target:
                idx += 1
            seg_len = max(1e-6, lengths[idx] - lengths[idx - 1])
            alpha = (target - lengths[idx - 1]) / seg_len
            pt = _lerp_pt(spine[idx - 1], spine[idx], alpha)

            # Smoothed tangent
            i0 = max(0, idx - 3)
            i1 = min(len(spine) - 1, idx + 3)
            tx = spine[i1].x() - spine[i0].x()
            ty = spine[i1].y() - spine[i0].y()
            mag = max(1e-6, math.hypot(tx, ty))
            # Outward normal (pointing up/left from track center)
            nx, ny = ty / mag, -tx / mag
            return pt, QPointF(nx, ny)

        self._tach_segments: List[Tuple[QPolygonF, QPointF, QPointF, bool]] = []
        gap_s = 0.0045
        seg_span = 1.0 / self.NUM_SEGMENTS
        half_thick = 16.0

        for seg in range(self.NUM_SEGMENTS):
            s0 = seg * seg_span + (gap_s * 0.5 if seg > 0 else 0.0)
            s1 = (seg + 1) * seg_span - (gap_s * 0.5 if seg < self.NUM_SEGMENTS - 1 else 0.0)
            sub_steps = 8 if (s0 < 0.48 and s1 > 0.20) else 2
            top_pts: List[QPointF] = []
            bot_pts: List[QPointF] = []
            for k in range(sub_steps + 1):
                sk = s0 + (s1 - s0) * (k / sub_steps)
                c, n = point_at_s(sk)
                # Slightly thicker at the diagonal base, sleek along horizontal
                ht = half_thick + (4.0 * max(0.0, 1.0 - sk / 0.35))
                top_pts.append(QPointF(c.x() + n.x() * ht, c.y() + n.y() * ht))
                bot_pts.append(QPointF(c.x() - n.x() * ht, c.y() - n.y() * ht))

            poly = QPolygonF(top_pts + list(reversed(bot_pts)))
            tick_pt, tick_n = point_at_s((seg + 1) * seg_span)
            label_pt = QPointF(tick_pt.x() - tick_n.x() * 30.0, tick_pt.y() - tick_n.y() * 30.0)
            seg_end_rpm = (seg + 1) * (self.MAX_RPM / self.NUM_SEGMENTS)
            is_redline = seg_end_rpm > self.REDLINE_RPM
            self._tach_segments.append((poly, tick_pt, label_pt, is_redline))

        # Build continuous spine curves for clean hairline track outline
        self._outer_rail = QPolygonF()
        self._inner_rail = QPolygonF()
        for i in range(121):
            sk = i / 120.0
            c, n = point_at_s(sk)
            ht = half_thick + (4.0 * max(0.0, 1.0 - sk / 0.35)) + 3.0
            self._outer_rail.append(QPointF(c.x() + n.x() * ht, c.y() + n.y() * ht))
            self._inner_rail.append(QPointF(c.x() - n.x() * ht, c.y() - n.y() * ht))

        # Dotted LED mesh pattern brush
        self._mesh_brush = self._create_mesh_brush()

    @staticmethod
    def _create_mesh_brush() -> QBrush:
        tile = QPixmap(6, 6)
        tile.fill(Qt.transparent)
        p = QPainter(tile)
        p.setPen(Qt.NoPen)
        p.setBrush(QColor(255, 255, 255, 195))
        p.drawRect(1, 1, 3, 3)
        p.end()
        return QBrush(tile)

    def paintEvent(self, event) -> None:
        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing, True)

        rev_limit_flash = (
            not self._is_calibrating
            and self._rpm >= self.SHIFT_RPM
            and self._shift_flash_on
        )

        # Pure deep black backdrop, flashing red/orange across the screen at the rev limit
        painter.fillRect(
            self.rect(),
            QColor(95, 24, 8) if rev_limit_flash else QColor(0, 0, 0),
        )

        self._draw_top_left_bars(painter)
        self._draw_top_center_header(painter)
        self._draw_tachometer(painter)
        self._draw_top_right_rpm_box(painter)
        self._draw_center_gear(painter)
        self._draw_right_temps(painter)

        if rev_limit_flash:
            painter.save()
            painter.setPen(QPen(QColor(255, 82, 28), 6.0))
            painter.setBrush(Qt.NoBrush)
            painter.drawRect(self.rect().adjusted(3, 3, -3, -3))
            painter.restore()

    def _draw_top_left_bars(self, painter: QPainter) -> None:
        # --- Fuel Bar (Top-Left Row 1) ---
        # Fuel pump icon
        painter.save()
        painter.setPen(QPen(QColor(210, 210, 210), 1.6))
        painter.setBrush(Qt.NoBrush)
        painter.drawRect(QRectF(22, 20, 11, 15))
        painter.drawRect(QRectF(24, 22, 7, 5))
        painter.drawLine(QPointF(33, 24), QPointF(36, 26))
        painter.drawLine(QPointF(36, 26), QPointF(36, 33))
        painter.drawLine(QPointF(20, 35), QPointF(35, 35))

        fuel_color = QColor(235, 60, 50) if self._low_fuel else QColor(245, 245, 245)
        painter.setPen(fuel_color)
        painter.setFont(_make_ui_font(12))
        painter.drawText(QRectF(42, 16, 138, 22), Qt.AlignRight | Qt.AlignVCenter, f"{int(round(self._fuel))}%")

        # Bar track
        bar_rect = QRectF(22, 41, 158, 6)
        painter.setPen(Qt.NoPen)
        painter.setBrush(QColor(42, 42, 42))
        painter.drawRect(bar_rect)
        # Low-fuel 20% red zone indicator under left tip
        painter.setBrush(QColor(215, 45, 45))
        painter.drawRect(QRectF(22, 48, 30, 2))
        fill_w = bar_rect.width() * (self._fuel / 100.0)
        if fill_w > 0:
            painter.setBrush(fuel_color)
            painter.drawRect(QRectF(bar_rect.left(), bar_rect.top(), fill_w, bar_rect.height()))

        # --- Lambda / AFR Bar (Top-Left Row 2) ---
        painter.setPen(QColor(210, 210, 210))
        painter.setFont(_make_ui_font(10))
        painter.drawText(QRectF(22, 57, 42, 20), Qt.AlignLeft | Qt.AlignVCenter, "AFR")
        painter.setPen(QColor(245, 245, 245))
        painter.setFont(_make_ui_font(12))
        painter.drawText(QRectF(62, 56, 118, 22), Qt.AlignRight | Qt.AlignVCenter, f"{self._lambda:.2f}")

        l_rect = QRectF(22, 81, 158, 6)
        painter.setPen(Qt.NoPen)
        painter.setBrush(QColor(42, 42, 42))
        painter.drawRect(l_rect)
        # Cold/rich blue marker left, lean orange/red marker right
        painter.setBrush(QColor(45, 145, 235))
        painter.drawRect(QRectF(22, 88, 26, 2))
        painter.setBrush(QColor(232, 116, 36))
        painter.drawRect(QRectF(154, 88, 26, 2))

        ratio = max(0.0, min(1.0, (self._lambda - 0.80) / 0.40))
        marker_x = l_rect.left() + ratio * (l_rect.width() - 6)
        painter.setBrush(QColor(245, 245, 245))
        painter.drawRect(QRectF(l_rect.left(), l_rect.top(), marker_x - l_rect.left() + 6, l_rect.height()))
        painter.setBrush(QColor(255, 148, 54))
        painter.drawRect(QRectF(marker_x, l_rect.top() - 1, 6, l_rect.height() + 2))
        painter.restore()

    def _draw_top_center_header(self, painter: QPainter) -> None:
        painter.save()
        # Compact logo + status badge cleanly positioned above horizontal tach
        if self._logo_pixmap is not None and not self._logo_pixmap.isNull():
            scaled = self._logo_pixmap.scaledToHeight(28, Qt.SmoothTransformation)
            painter.drawPixmap(268, 18, scaled)
            badge_x = 276 + scaled.width()
        else:
            painter.setPen(QColor(232, 116, 36))
            painter.setFont(_make_ui_font(12))
            painter.drawText(QRectF(268, 18, 52, 28), Qt.AlignLeft | Qt.AlignVCenter, "WWR")
            badge_x = 324

        if self._is_calibrating:
            badge_text = "CALIBRATING"
            dot_color = QColor(255, 175, 45)
        elif self._low_fuel:
            badge_text = "LOW FUEL"
            dot_color = QColor(235, 55, 50)
        else:
            badge_text = "RUNNING"
            dot_color = QColor(46, 204, 113)

        painter.setPen(Qt.NoPen)
        painter.setBrush(dot_color)
        painter.drawEllipse(QPointF(badge_x + 6, 32), 4.5, 4.5)
        painter.setPen(dot_color if self._low_fuel else QColor(210, 210, 210))
        painter.setFont(_make_ui_font(10))
        painter.drawText(QRectF(badge_x + 16, 20, 160, 24), Qt.AlignLeft | Qt.AlignVCenter, badge_text)
        painter.restore()

    def _draw_tachometer(self, painter: QPainter) -> None:
        painter.save()
        shift_active = (
            not self._is_calibrating
            and self._rpm >= self.SHIFT_RPM
            and self._shift_flash_on
        )

        # Hairline outer and inner guide rails
        painter.setPen(QPen(QColor(95, 95, 95), 1.3))
        painter.drawPolyline(self._outer_rail)
        painter.setPen(QPen(QColor(70, 70, 70), 1.1))
        painter.drawPolyline(self._inner_rail)

        rpm_per_seg = self.MAX_RPM / self.NUM_SEGMENTS
        active_float = self._rpm / rpm_per_seg

        for idx, (poly, _tick_pt, label_pt, is_redline) in enumerate(self._tach_segments):
            lit = active_float > idx
            is_tip = lit and active_float <= (idx + 1)

            if lit:
                if shift_active:
                    base_fill = QColor(245, 55, 45, 225)
                    border_col = QColor(255, 220, 210)
                elif is_redline:
                    base_fill = QColor(215, 40, 35, 205)
                    border_col = QColor(255, 95, 85)
                else:
                    # Burnt-orange gradient toward active tip
                    base_fill = QColor(232, 116, 36, 175) if not is_tip else QColor(255, 162, 66, 230)
                    border_col = QColor(255, 148, 54) if not is_tip else QColor(255, 235, 205)

                painter.setPen(QPen(border_col, 2.0 if is_tip else 1.2))
                painter.setBrush(base_fill)
                painter.drawPolygon(poly)
                # Dotted LED mesh overlay inside the segment
                painter.setPen(Qt.NoPen)
                painter.setBrush(self._mesh_brush)
                painter.drawPolygon(poly)
            else:
                border_col = QColor(115, 34, 34) if is_redline else QColor(52, 52, 52)
                painter.setPen(QPen(border_col, 1.0))
                painter.setBrush(QColor(18, 8, 8) if is_redline else QColor(12, 12, 12))
                painter.drawPolygon(poly)

            # Segment tick numerals at every 1000 RPM (odd indices 1, 3, ..., 17 -> 1..9)
            if idx % 2 == 1:
                num = (idx + 1) // 2
                num_color = (
                    QColor(255, 95, 85) if is_redline and lit
                    else QColor(235, 235, 235) if lit
                    else QColor(165, 55, 55) if is_redline
                    else QColor(145, 145, 145)
                )
                painter.setPen(num_color)
                painter.setFont(_make_ui_font(11))
                lx = label_pt.x()
                ly = label_pt.y()
                if num <= 3:
                    lx += 8
                    ly += 2
                painter.drawText(QRectF(lx - 13, ly - 10, 26, 20), Qt.AlignCenter, str(num))

        painter.restore()

    def _draw_top_right_rpm_box(self, painter: QPainter) -> None:
        painter.save()
        box = QRectF(638, 18, 144, 78)
        shift_flash = (
            not self._is_calibrating
            and self._rpm >= self.SHIFT_RPM
            and self._shift_flash_on
        )
        border = QColor(235, 55, 50) if shift_flash else QColor(58, 58, 58)
        fill = QColor(45, 10, 10) if shift_flash else QColor(10, 10, 10)
        painter.setPen(QPen(border, 1.5))
        painter.setBrush(fill)
        painter.drawRoundedRect(box, 3, 3)

        rpm_int = int(round(self._rpm))
        draw_vector_digits(
            painter,
            QRectF(646, 25, 128, 42),
            str(rpm_int),
            QColor(255, 255, 255),
            align=Qt.AlignRight,
        )
        painter.setPen(QColor(175, 175, 175))
        painter.setFont(_make_ui_font(10))
        painter.drawText(QRectF(646, 70, 128, 20), Qt.AlignRight | Qt.AlignVCenter, "RPM")
        painter.restore()

    def _draw_center_gear(self, painter: QPainter) -> None:
        painter.save()
        # Horizontal dotted leader lines flanking the Gear display (from reference image)
        dot_pen = QPen(QColor(180, 180, 180), 2.0, Qt.DotLine)
        painter.setPen(dot_pen)
        painter.drawLine(QPointF(164, 286), QPointF(306, 286))
        painter.drawLine(QPointF(494, 286), QPointF(574, 286))

        if not self._is_calibrating and self._rpm >= self.SHIFT_RPM:
            gear_color = QColor(255, 72, 32) if self._shift_flash_on else QColor(255, 170, 55)
        elif not self._is_calibrating and self._rpm >= self.REDLINE_RPM:
            gear_color = QColor(255, 120, 32) if self._shift_flash_on else QColor(255, 255, 255)
        else:
            gear_color = QColor(255, 255, 255)
        draw_vector_digits(
            painter,
            QRectF(315, 174, 170, 210),
            self._gear,
            gear_color,
            align=Qt.AlignCenter,
            thickness_ratio=0.17,
            dim_inactive=QColor(255, 255, 255, 8),
        )

        painter.setPen(QColor(170, 170, 170))
        painter.setFont(_make_ui_font(13))
        painter.drawText(QRectF(330, 392, 140, 24), Qt.AlignCenter, "GEAR")
        painter.restore()

    def _draw_right_temps(self, painter: QPainter) -> None:
        painter.save()

        cell_x = 592.0
        cell_w = 186.0

        # --- Row 1: Exhaust Temp Cell ---
        ex_cell = QRectF(cell_x, 204.0, cell_w, 102.0)
        ex_hot = self._exhaust_temp is not None and self._exhaust_temp >= 850
        painter.setPen(QPen(QColor(180, 70, 35) if ex_hot else QColor(42, 42, 42), 1.2))
        painter.setBrush(QColor(26, 10, 6) if ex_hot else QColor(8, 8, 8))
        painter.drawRoundedRect(ex_cell, 3, 3)

        painter.setPen(QColor(232, 116, 36) if ex_hot else QColor(155, 155, 155))
        painter.setFont(_make_ui_font(9))
        painter.drawText(QRectF(cell_x + 12, 212, cell_w - 24, 16), Qt.AlignLeft | Qt.AlignVCenter, "EXHAUST °C")

        ex_str = "--" if self._exhaust_temp is None else str(int(round(self._exhaust_temp)))
        ex_color = QColor(255, 95, 55) if ex_hot else QColor(255, 255, 255)
        draw_vector_digits(
            painter,
            QRectF(cell_x + 14, 236, cell_w - 28, 42),
            ex_str,
            ex_color,
            align=Qt.AlignRight,
            thickness_ratio=0.16,
            dim_inactive=QColor(255, 255, 255, 8),
        )

        # Exhaust thermal accent bar
        ex_bar = QRectF(cell_x + 12, 290, cell_w - 24, 5)
        ex_grad = QLinearGradient(ex_bar.left(), 0, ex_bar.right(), 0)
        ex_grad.setColorAt(0.0, QColor(75, 75, 75))
        ex_grad.setColorAt(0.65, QColor(232, 116, 36))
        ex_grad.setColorAt(1.0, QColor(225, 45, 45))
        painter.setPen(Qt.NoPen)
        painter.setBrush(QBrush(ex_grad))
        painter.drawRect(ex_bar)
        if self._exhaust_temp is not None:
            ex_ratio = max(0.0, min(1.0, (self._exhaust_temp - 200.0) / 800.0))
            ex_x = ex_bar.left() + ex_ratio * (ex_bar.width() - 5)
            painter.setBrush(QColor(255, 255, 255))
            painter.drawRect(QRectF(ex_x, ex_bar.top() - 2, 5, ex_bar.height() + 4))

        # --- Row 2: Coolant Temp Cell ---
        cool_cell = QRectF(cell_x, 318.0, cell_w, 106.0)
        cool_hot = self._coolant is not None and self._coolant >= 105
        painter.setPen(QPen(QColor(185, 45, 40) if cool_hot else QColor(42, 42, 42), 1.2))
        painter.setBrush(QColor(28, 8, 8) if cool_hot else QColor(8, 8, 8))
        painter.drawRoundedRect(cool_cell, 3, 3)

        painter.setPen(QColor(235, 75, 65) if cool_hot else QColor(155, 155, 155))
        painter.setFont(_make_ui_font(9))
        painter.drawText(QRectF(cell_x + 12, 326, cell_w - 24, 16), Qt.AlignLeft | Qt.AlignVCenter, "COOLANT °C")

        cool_str = "--" if self._coolant is None else str(int(round(self._coolant)))
        cool_color = QColor(235, 65, 55) if cool_hot else QColor(245, 245, 245)
        draw_vector_digits(
            painter,
            QRectF(cell_x + 14, 350, cell_w - 28, 42),
            cool_str,
            cool_color,
            align=Qt.AlignRight,
            thickness_ratio=0.16,
            dim_inactive=QColor(255, 255, 255, 8),
        )

        # Slim thermal bar (blue cold -> neutral -> red hot)
        t_bar = QRectF(cell_x + 12, 406, cell_w - 24, 5)
        grad = QLinearGradient(t_bar.left(), 0, t_bar.right(), 0)
        grad.setColorAt(0.0, QColor(45, 145, 235))
        grad.setColorAt(0.55, QColor(90, 90, 90))
        grad.setColorAt(1.0, QColor(225, 45, 45))
        painter.setPen(Qt.NoPen)
        painter.setBrush(QBrush(grad))
        painter.drawRect(t_bar)

        if self._coolant is not None:
            c_ratio = max(0.0, min(1.0, (self._coolant - 40.0) / 80.0))
            c_x = t_bar.left() + c_ratio * (t_bar.width() - 5)
            painter.setBrush(QColor(255, 255, 255))
            painter.drawRect(QRectF(c_x, t_bar.top() - 2, 5, t_bar.height() + 4))

        painter.restore()


# Retained non-recursive backwards-compatible gauges if imported directly
class DialGauge(QWidget):
    """A custom widget to display a value as a dial gauge."""

    def __init__(self, title="Gauge", unit="Units", min_val=0, max_val=100, parent=None, minx=100, miny=100):
        super().__init__(parent)
        self.title = title
        self.unit = unit
        self.min_val = min_val
        self.max_val = max_val
        self._value = min_val
        self.setMinimumSize(minx, miny)
        self.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Expanding)

    def setValue(self, value):
        self._value = max(self.min_val, min(self.max_val, value))
        self.update()

    def value(self):
        return self._value

    def paintEvent(self, event):
        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing)
        side = min(self.width(), self.height())
        painter.translate((self.width() - side) / 2, (self.height() - side) / 2)
        painter.setWindow(-100, -100, 200, 200)
        painter.setPen(QPen(Qt.black, 2))
        painter.setBrush(QBrush(QColor(240, 240, 240)))
        painter.drawEllipse(-95, -95, 190, 190)


class FuelGauge(QWidget):
    """A custom widget to display fuel level as a vertical color-changing bar."""

    def __init__(self, min_val=0, max_val=100, parent=None):
        super().__init__(parent)
        self.min_val = min_val
        self.max_val = max_val
        self._value = max_val
        self.setMinimumWidth(50)
        self.setSizePolicy(QSizePolicy.Maximum, QSizePolicy.Expanding)

    def setValue(self, value):
        self._value = max(self.min_val, min(self.max_val, value))
        self.update()

    def value(self):
        return self._value
