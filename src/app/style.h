#pragma once

// Central palette and widget styling for the single, permanent dark interface.
inline constexpr auto applicationStyle = R"(
QWidget { background: #0d0e10; color: #e0e2e5; font-family: 'Segoe UI', 'Noto Sans', sans-serif; font-size: 12px; }
QLabel { background: transparent; }
QMainWindow, QDialog { background: #0d0e10; }
QFrame#toolbar { background: #141518; border-bottom: 1px solid #292c31; }
QFrame#sidebar { background: #141518; border-left: 1px solid #292c31; }
QFrame#viewer { background: #090a0c; border: 1px solid #22252a; }
QWidget#simulatorExposure { background: transparent; }
QLabel#brand { font-size: 15px; font-weight: 700; letter-spacing: 1px; }
QLabel#section { color: #e0e2e5; font-size: 11px; font-weight: 700; letter-spacing: 1px; }
QLabel#muted { color: #969aa3; }
QLabel#viewerTitle { color: #c6cbd1; font-size: 11px; font-weight: 600; letter-spacing: 1px; }
QLabel#viewerHint { color: #777d86; font-size: 13px; }
QLabel#simulation { color: #d0ac70; font-size: 11px; font-weight: 600; }
QPushButton, QComboBox, QSpinBox { background: #1b1d21; border: 1px solid #30343a; border-radius: 2px; min-height: 26px; padding: 0 8px; selection-background-color: #416e99; }
QPushButton:hover, QComboBox:hover, QSpinBox:hover { background: #25282d; border-color: #454b53; }
QPushButton:pressed { background: #30353b; }
QPushButton:checked { background: #29465e; border-color: #6195c9; color: #f0f4f8; }
QPushButton:focus, QComboBox:focus, QSpinBox:focus { border: 1px solid #6195c9; }
QPushButton:disabled, QComboBox:disabled, QSpinBox:disabled { color: #555961; background: #17181b; border-color: #24262a; }
QPushButton#primary { background: #365d82; border-color: #4779a8; color: #f0f4f8; font-weight: 600; }
QPushButton#primary:hover { background: #416e99; }
QPushButton#primary:focus { border-color: #83b1dd; }
QPushButton#primary:disabled { background: #202931; color: #606c77; border-color: #29343d; }
QComboBox::drop-down { border: 0; width: 20px; }
QComboBox::down-arrow { image: none; }
QComboBox QAbstractItemView { background: #1b1d21; color: #e0e2e5; selection-background-color: #365d82; border: 1px solid #363a41; outline: 0; }
QProgressBar { background: #202226; border: 0; height: 3px; text-align: center; }
QProgressBar::chunk { background: #6195c9; }
QStatusBar { background: #141518; color: #969aa3; border-top: 1px solid #292c31; }
QStatusBar::item { border: 0; }
QToolTip { color: #e0e2e5; background: #25282d; border: 1px solid #41464e; padding: 5px; }
QPlainTextEdit { background: #101114; border: 1px solid #292c31; selection-background-color: #365d82; }
)";
