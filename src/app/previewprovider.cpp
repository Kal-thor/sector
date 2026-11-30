#include "previewprovider.h"
#include <KConfigGroup>
#include <KFileItem>
#include <KIO/PreviewJob>
#include <KSharedConfig>
#include <QCoreApplication>
#include <QPixmap>
#include <QPointer>
#include <QQuickTextureFactory>
#include <QUrl>

namespace {
class PreviewResponse : public QQuickImageResponse {
public:
    PreviewResponse(const QUrl &url, const QSize &size) : m_url(url), m_size(size) {
        // KIO jobs need the GUI thread's event loop; image responses may be made elsewhere.
        moveToThread(QCoreApplication::instance()->thread());
        QMetaObject::invokeMethod(this, [this] { start(); }, Qt::QueuedConnection);
    }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_error; }
    void cancel() override {
        if (m_job) m_job->kill();
        finish(QStringLiteral("cancelled"));
    }

private:
    void start() {
        if (m_done) return;
        if (!m_url.isLocalFile() || m_size.isEmpty()) { finish(QStringLiteral("no preview")); return; }
        static const QStringList enabled = PreviewProvider::plugins();
        const KFileItem item(m_url);
        auto *job = new KIO::PreviewJob(KFileItemList{item}, m_size, &enabled);
        job->setScaleType(KIO::PreviewJob::ScaledAndCached);
        job->setIgnoreMaximumSize(false);
        m_job = job;
        connect(job, &KIO::PreviewJob::gotPreview, this, [this](const KFileItem &, const QPixmap &pixmap) {
            m_image = pixmap.toImage();
            finish({});
        });
        connect(job, &KIO::PreviewJob::failed, this, [this](const KFileItem &) { finish(QStringLiteral("no preview")); });
        connect(job, &KJob::result, this, [this](KJob *) { if (!m_done) finish(QStringLiteral("no preview")); });
    }
    void finish(const QString &error) {
        if (m_done) return;
        m_done = true;
        // Nothing to preview is normal (a folder of text files, say): answer with a
        // 1x1 transparent marker instead of an error, so QML keeps the icon quietly.
        m_error = error == QStringLiteral("cancelled") ? error : QString();
        if (!error.isEmpty() || m_image.isNull()) {
            m_image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
            m_image.fill(Qt::transparent);
        }
        emit finished();
    }
    QUrl m_url;
    QSize m_size;
    QImage m_image;
    QString m_error;
    QPointer<KIO::PreviewJob> m_job;
    bool m_done = false;
};
}

QString PreviewProvider::urlFromId(const QString &id) {
    const int q = id.lastIndexOf(QLatin1Char('?'));
    return q < 0 ? id : id.left(q);
}
QStringList PreviewProvider::plugins() {
    // Same choice as Dolphin: its configured list, else KDE's default set.
    const auto group = KSharedConfig::openConfig(QStringLiteral("dolphinrc"))->group(QStringLiteral("PreviewSettings"));
    QStringList list = group.readEntry("Plugins", QStringList());
    if (list.isEmpty()) {
        list = KIO::PreviewJob::defaultPlugins();
        if (!list.contains(QStringLiteral("directorythumbnail"))) list << QStringLiteral("directorythumbnail");
    }
    return list;
}
QQuickImageResponse *PreviewProvider::requestImageResponse(const QString &id, const QSize &requestedSize) {
    const QSize size = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(128, 128);
    return new PreviewResponse(QUrl(urlFromId(id)), size);
}
