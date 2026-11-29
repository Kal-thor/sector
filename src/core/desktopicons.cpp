#include "desktopicons.h"
#include <QHash>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

namespace Fences {
int desktopIconSize(const QByteArray &appletsrc, int screen) {
  static const int sizes[] = {22, 32, 48, 64, 96, 128, 256};
  constexpr int fallback = 64;
  // Top-level desktop containments and their General config, by containment id.
  static const QRegularExpression containment(QStringLiteral("^\\[Containments\\]\\[(\\d+)\\]$"));
  static const QRegularExpression general(QStringLiteral("^\\[Containments\\]\\[(\\d+)\\]\\[Configuration\\]\\[General\\]$"));
  QHash<QString, QHash<QString, QString>> containments, config;
  QHash<QString, QString> *current = nullptr;
  for (const auto &raw : QString::fromUtf8(appletsrc).split(QLatin1Char('\n'))) {
    const auto line = raw.trimmed();
    if (line.startsWith(QLatin1Char('['))) {
      current = nullptr;
      if (auto m = containment.match(line); m.hasMatch())
        current = &containments[m.captured(1)];
      else if (auto g = general.match(line); g.hasMatch())
        current = &config[g.captured(1)];
      continue;
    }
    const int eq = line.indexOf(QLatin1Char('='));
    if (current && eq > 0)
      current->insert(line.left(eq), line.mid(eq + 1));
  }
  QString chosen;
  for (auto it = containments.cbegin(); it != containments.cend(); ++it) {
    if (it->value(QStringLiteral("plugin")) != QLatin1String("org.kde.plasma.folder"))
      continue;
    if (chosen.isEmpty() || it->value(QStringLiteral("lastScreen")).toInt() == screen)
      chosen = it.key();
  }
  if (chosen.isEmpty() || !config.value(chosen).contains(QStringLiteral("iconSize")))
    return fallback;
  bool ok = false;
  const int index = config.value(chosen).value(QStringLiteral("iconSize")).toInt(&ok);
  return ok && index >= 0 && index < int(std::size(sizes)) ? sizes[index] : fallback;
}
}
