#pragma once

// 界面配色与字号。取值见概要设计 §12.2、§12.3，代码中不另配颜色。

#include <QColor>

namespace theme {

inline QColor battlefield() { return QColor(0x0E, 0x14, 0x18); }
inline QColor panel() { return QColor(0x16, 0x1E, 0x24); }
inline QColor divider() { return QColor(0x26, 0x32, 0x3A); }
inline QColor text() { return QColor(0xE6, 0xED, 0xF3); }
inline QColor textMuted() { return QColor(0x8B, 0x9A, 0xA6); }
inline QColor red() { return QColor(0xD9, 0x53, 0x4F); }
inline QColor blue() { return QColor(0x4A, 0x90, 0xD9); }
inline QColor obstacle() { return QColor(0x2B, 0x3A, 0x42); }
inline QColor accent() { return QColor(0xF0, 0xC6, 0x74); }
inline QColor warning() { return QColor(0xE8, 0x56, 0x4A); }

// 阵营色。
inline QColor sideColor(int isRed) { return isRed ? red() : blue(); }

// 字号。
constexpr int fontSizeTitle = 14;
constexpr int fontSizeBody = 12;
constexpr int fontSizeLabel = 10;

}  // namespace theme
