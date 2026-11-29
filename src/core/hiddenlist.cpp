#include "hiddenlist.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>

namespace Fences {

namespace {
bool representable(const QString &name) {
    return !name.isEmpty() && name != QLatin1String(".") && name != QLatin1String("..")
        && !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\n'))
        && !name.contains(QLatin1Char('\r'));
}
}

HiddenList::HiddenList(QString directory, QString statePath)
    : m_directory(std::move(directory)), m_statePath(std::move(statePath)) {
    QFile f(m_statePath);
    if (f.open(QIODevice::ReadOnly)) {
        const auto o = QJsonDocument::fromJson(f.readAll()).object();
        for (const auto &v : o.value(QStringLiteral("owned")).toArray())
            if (v.isString() && representable(v.toString()))
                m_state.owned.append(v.toString());
        m_state.createdFile = o.value(QStringLiteral("createdFile")).toBool();
    }
}

QString HiddenList::filePath() const { return m_directory + QStringLiteral("/.hidden"); }

QByteArray HiddenList::merge(const QByteArray &current, bool exists, const HiddenListState &state,
                             const QStringList &desired, HiddenListState *next, bool *removeFile,
                             QStringList *skipped) {
    const QSet<QString> owned(state.owned.cbegin(), state.owned.cend());
    QSet<QString> wanted;
    for (const auto &name : desired) {
        if (representable(name))
            wanted.insert(name);
        else if (skipped)
            skipped->append(name);
    }
    // Keep every line where it is: user lines always, our lines while still
    // wanted. New names are appended. Avoids rewriting an unchanged file.
    QStringList kept, userLines;
    QSet<QString> present;
    QStringList lines = QString::fromUtf8(current).split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast(); // trailing newline, not a blank line
    for (const auto &line : std::as_const(lines)) {
        if (owned.contains(line) && !wanted.contains(line))
            continue;
        if (owned.contains(line) && present.contains(line))
            continue; // duplicate of our own line
        kept.append(line);
        present.insert(line);
        if (!owned.contains(line))
            userLines.append(line);
    }
    QStringList add;
    for (const auto &name : desired)
        if (wanted.contains(name) && !present.contains(name) && !add.contains(name))
            add.append(name);
    add.sort();
    QStringList mine;
    for (const auto &line : std::as_const(kept))
        if (owned.contains(line))
            mine.append(line);
    mine += add;
    mine.sort();
    const bool userContent = std::any_of(userLines.cbegin(), userLines.cend(),
                                         [](const QString &l) { return !l.isEmpty(); });
    next->owned = mine;
    // Once the user writes their own entries, the file is theirs to keep.
    next->createdFile = (state.createdFile || (!exists && !add.isEmpty())) && !userContent;
    *removeFile = next->createdFile && mine.isEmpty();
    if (*removeFile)
        next->createdFile = false;
    QByteArray out;
    for (const auto &line : std::as_const(kept) + add)
        out += line.toUtf8() + '\n';
    return out;
}

HiddenListState HiddenList::pendingState(const HiddenListState &before, const HiddenListState &after) {
    HiddenListState pending{before.owned, before.createdFile || after.createdFile};
    for (const auto &name : after.owned)
        if (!pending.owned.contains(name))
            pending.owned.append(name);
    pending.owned.sort();
    return pending;
}

bool HiddenList::saveState(const HiddenListState &state, QString *error) const {
    QDir().mkpath(QFileInfo(m_statePath).absolutePath());
    QSaveFile f(m_statePath);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("owned"), QJsonArray::fromStringList(state.owned)},
                                      {QStringLiteral("createdFile"), state.createdFile}})
                .toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

bool HiddenList::apply(const QStringList &names, QString *error) {
    QFile file(filePath());
    const bool exists = file.exists();
    QByteArray current;
    if (exists) {
        if (!file.open(QIODevice::ReadOnly)) {
            if (error) *error = file.errorString();
            return false;
        }
        current = file.readAll();
        file.close();
    }
    HiddenListState next;
    bool remove = false;
    const QByteArray content = merge(current, exists, m_state, names, &next, &remove);
    if ((remove ? !exists : content == current) && next.owned == m_state.owned
        && next.createdFile == m_state.createdFile)
        return true;
    if (!saveState(pendingState(m_state, next), error))
        return false;
    if (remove) {
        if (exists && !QFile::remove(filePath())) {
            if (error) *error = QStringLiteral("Could not remove ") + filePath();
            return false;
        }
    } else if (content != current || !exists) {
        // Write beside it and rename into place, so KIO never reads half a list.
        QSaveFile out(filePath());
        out.setDirectWriteFallback(false);
        if (!out.open(QIODevice::WriteOnly)) {
            if (error) *error = out.errorString();
            return false;
        }
        out.write(content);
        if (!out.commit()) {
            if (error) *error = out.errorString();
            return false;
        }
    }
    if (!saveState(next, error))
        return false;
    m_state = next;
    return true;
}

}
