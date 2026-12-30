#pragma once
#include <QIcon>

// Drawn in code so they look the same everywhere, whatever icon theme is installed.
enum class Glyph { Play, Pause, Previous, Next, Volume, Muted, Fullscreen, Back, Folder, Film, Up };
QIcon glyph(Glyph g, const QColor &color);
