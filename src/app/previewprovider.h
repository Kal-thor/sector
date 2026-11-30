#pragma once
#include <QQuickAsyncImageProvider>
#include <QStringList>

// image://sectorpreview/<encoded file URL>?<version>  — a thumbnail made by KDE's
// own preview plugins (the ones Dolphin uses), including folder previews that
// show a few of the folder's contents. When nothing can be previewed the answer
// is a 1x1 transparent image, so QML keeps the plain icon without logging errors.
class PreviewProvider : public QQuickAsyncImageProvider {
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;
    // Dolphin's chosen plugins if it has a list, else KDE's defaults plus folder previews.
    static QStringList plugins();
    // The file URL inside an id ("file:///a%20b?123" -> "file:///a%20b").
    static QString urlFromId(const QString &id);
};
