"""Splash screen widget displayed during dashboard startup (800x480)."""

from PySide6.QtCore import Qt
from PySide6.QtGui import QFont, QPixmap
from PySide6.QtWidgets import QFrame, QLabel, QVBoxLayout, QWidget


class SplashScreen(QWidget):
    """Displays the team logo centered on a dark motorsport splash screen."""

    def __init__(self, logo_path, parent=None):
        super().__init__(parent)
        self.setFixedSize(800, 480)
        self.setStyleSheet("background-color: #000000;")

        self.Layout = QVBoxLayout(self)
        self.Layout.setAlignment(Qt.AlignCenter)
        self.Layout.setSpacing(16)
        self.setLayout(self.Layout)

        self.label = QLabel(self)
        self.label.setAlignment(Qt.AlignCenter)
        self.pixmap = QPixmap(str(logo_path)) if logo_path is not None else QPixmap()
        if not self.pixmap.isNull():
            self.pixmap = self.pixmap.scaledToWidth(280, Qt.SmoothTransformation)
            self.label.setPixmap(self.pixmap)
        else:
            print(f"Warning: Logo file not found: {logo_path}")
            self.label.setText("WRENCH WEILDERS RACING")
            self.label.setStyleSheet("color: #FFFFFF; font-size: 28px; font-weight: bold;")

        accent = QFrame(self)
        accent.setFixedSize(220, 3)
        accent.setStyleSheet("background-color: #E87424; border: none;")

        subtitle = QLabel("TELEMETRY CLUSTER", self)
        subtitle.setAlignment(Qt.AlignCenter)
        sub_font = QFont()
        sub_font.setStyleHint(QFont.SansSerif)
        sub_font.setPointSize(11)
        sub_font.setWeight(QFont.Bold)
        subtitle.setFont(sub_font)
        subtitle.setStyleSheet("color: #9A9A9A; letter-spacing: 3px;")

        self.Layout.addWidget(self.label)
        self.Layout.addWidget(accent, alignment=Qt.AlignCenter)
        self.Layout.addWidget(subtitle)
