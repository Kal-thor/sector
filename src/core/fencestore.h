#pragma once
#include "fencedocument.h"
#include <QString>

namespace Fences {

// Owns the on-disk JSON. Writes are atomic; the previous good file is kept as .bak.
class FenceStore {
public:
    explicit FenceStore(QString path);
    QString path() const { return m_path; }
    QString backupPath() const { return m_path + QStringLiteral(".bak"); }

    enum class LoadResult { Loaded, Missing, RecoveredFromBackup, Corrupt, NewerVersion };
    LoadResult load(FenceDocument &doc, QString *message = nullptr);
    bool save(const FenceDocument &doc, QString *error = nullptr);
    bool readOnly() const { return m_readOnly; }

private:
    QString m_path;
    bool m_readOnly = false;
};

}
