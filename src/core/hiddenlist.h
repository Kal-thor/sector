#pragma once
#include <QByteArray>
#include <QString>
#include <QStringList>

namespace Fences {

struct HiddenListState {
    QStringList owned;        // names this helper added to .hidden
    bool createdFile = false; // .hidden did not exist before the helper wrote it
};

// Maintains the helper's own entries in a folder's KDE `.hidden` list (one
// exact file name per line). Lines written by anyone else are never touched.
// Ownership is recorded in a separate state file because `.hidden` has no
// comment syntax.
class HiddenList {
public:
    HiddenList(QString directory, QString statePath);

    // Make exactly `names` the helper's hidden entries. Returns false on I/O error.
    bool apply(const QStringList &names, QString *error);
    bool release(QString *error) { return apply({}, error); }
    QStringList owned() const { return m_state.owned; }
    QString filePath() const;

    // Pure merge used by apply(). `skipped` receives names that a line-based
    // list cannot represent (empty, ".", "..", containing '/', '\n' or '\r').
    static QByteArray merge(const QByteArray &current, bool exists, const HiddenListState &state,
                            const QStringList &desired, HiddenListState *next, bool *removeFile,
                            QStringList *skipped = nullptr);
    // State to persist BEFORE touching the file: the union of old and new
    // owned names, so a crash mid-update never turns our line into a user line.
    static HiddenListState pendingState(const HiddenListState &before, const HiddenListState &after);

private:
    bool saveState(const HiddenListState &state, QString *error) const;
    QString m_directory;
    QString m_statePath;
    HiddenListState m_state;
};

}
