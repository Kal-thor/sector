#include "fencestore.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
namespace Fences {
namespace {
bool atomicWrite(const QString &path, const QByteArray &bytes, QString *error) {
  QSaveFile file(path);
  file.setDirectWriteFallback(false);
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
      !file.commit()) {
    if (error)
      *error =
          QStringLiteral("Cannot write %1: %2").arg(path, file.errorString());
    return false;
  }
  return true;
}
} // namespace
FenceStore::FenceStore(QString path) : m_path(std::move(path)) {}
FenceStore::LoadResult FenceStore::load(FenceDocument &doc, QString *message) {
  if (message)
    message->clear();
  m_readOnly = false;
  bool primaryExists = QFileInfo::exists(m_path),
       backupExists = QFileInfo::exists(backupPath());
  if (!primaryExists && !backupExists) {
    doc = FenceDocument{};
    return LoadResult::Missing;
  }
  QString problem;
  for (const auto &candidate : {m_path, backupPath()}) {
    if (!QFileInfo::exists(candidate))
      continue;
    QFile file(candidate);
    if (!file.open(QIODevice::ReadOnly)) {
      problem = file.errorString();
      continue;
    }
    QString error;
    int version = 0;
    auto loaded = FenceDocument::fromJson(file.readAll(), &error, &version);
    if (version > SchemaVersion) {
      m_readOnly = true;
      if (message)
        *message = QStringLiteral("Newer schema in %1; saving disabled")
                       .arg(candidate);
      return LoadResult::NewerVersion;
    }
    if (!error.isEmpty()) {
      problem = error;
      continue;
    }
    doc = loaded;
    if (candidate == m_path)
      return LoadResult::Loaded;
    if (message)
      *message = QStringLiteral(
          "Recovered from backup; primary file was missing or invalid");
    return LoadResult::RecoveredFromBackup;
  }
  if (message)
    *message = QStringLiteral("Cannot load document or backup: ") + problem;
  return LoadResult::Corrupt;
}
bool FenceStore::save(const FenceDocument &doc, QString *error) {
  if (error)
    error->clear();
  if (m_readOnly) {
    if (error)
      *error =
          QStringLiteral("Document is read-only because its schema is newer");
    return false;
  }
  // Recheck both files even when load() has not been called, or another writer
  // changed them.
  for (const auto &candidate : {m_path, backupPath()}) {
    QFile file(candidate);
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
      continue;
    int version = 0;
    FenceDocument::fromJson(file.readAll(), nullptr, &version);
    if (version > SchemaVersion) {
      m_readOnly = true;
      if (error)
        *error = QStringLiteral("Refusing to overwrite newer schema in %1")
                     .arg(candidate);
      return false;
    }
  }
  const auto serialized = doc.toJson();
  QString validationError;
  auto checked = FenceDocument::fromJson(serialized, &validationError);
  if (validationError.isEmpty() && checked.toJson() != serialized)
    validationError =
        QStringLiteral("Document contains non-normalized or invalid values");
  if (!validationError.isEmpty()) {
    if (error)
      *error = QStringLiteral("Refusing invalid document: ") + validationError;
    return false;
  }
  if (!QDir().mkpath(QFileInfo(m_path).absolutePath())) {
    if (error)
      *error = QStringLiteral("Cannot create configuration directory");
    return false;
  }
  if (QFileInfo::exists(m_path)) {
    QFile previous(m_path);
    if (!previous.open(QIODevice::ReadOnly)) {
      if (error)
        *error = previous.errorString();
      return false;
    }
    const auto bytes = previous.readAll();
    QString validation;
    FenceDocument::fromJson(bytes, &validation);
    if (validation.isEmpty() && !atomicWrite(backupPath(), bytes, error))
      return false;
  }
  return atomicWrite(m_path, serialized, error);
}
} // namespace Fences
