#pragma once
#include <QByteArray>

namespace Fences {
// Icon size (px) of the stock desktop on `screen`, read from Plasma's
// plasma-org.kde.plasma.desktop-appletsrc text. Folder View stores an index:
// 0=22 1=32 2=48 3=64 (default) 4=96 5=128 6=256. Unknown/missing: 64.
int desktopIconSize(const QByteArray &appletsrc, int screen = 0);
}
