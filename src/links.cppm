module;
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeDatabase>
#include <QProcess>
#include <QTemporaryFile>
#include <QUrl>

export module leaf.links;

export namespace leaf {
bool webUrl(const QUrl& url) {
    return url.isValid() && !url.host().isEmpty()
        && (url.scheme() == "https" || url.scheme() == "http");
}

QString localPath(const QUrl& url, const QString& folder) {
    if (!url.isValid() || (!url.isRelative() && !url.isLocalFile())) return {};
    if (!url.authority().isEmpty() && !(url.isLocalFile() && url.authority() == "localhost")) return {};
    auto path = url.path(QUrl::FullyDecoded);
    if (path.isEmpty() || path.contains(QChar::Null) || path.startsWith("//") || path.startsWith("\\\\")) return {};
    if (QDir::isRelativePath(path) && folder.isEmpty()) return {};
    return QDir(folder).absoluteFilePath(path);
}

bool openImage(const QFileInfo& file, const QString& reader) {
    if (!file.isFile() || !file.isReadable()) return false;
    const auto path = file.absoluteFilePath();
    QMimeDatabase db;
    const auto extension = db.mimeTypeForFile(file, QMimeDatabase::MatchExtension);
    const auto content = db.mimeTypeForFile(file, QMimeDatabase::MatchContent);
    // The desktop may have decoders that Leaf lacks. Only dispatch image
    // files, never a different file type merely given a picture's suffix.
    if (!content.name().startsWith("image/") && QImageReader::imageFormat(path).isEmpty()) return false;
    auto fallback = [path, reader] {
        return QProcess::startDetached(reader, {"--image", "--", path});
    };
    if (!extension.name().startsWith("image/") && !extension.isDefault()) return fallback();
#ifdef Q_OS_LINUX
    // xdg-open can start successfully and then report no associated viewer.
    // Observe its exit asynchronously so reading remains responsive.
    auto opener = new QProcess(QCoreApplication::instance());
    opener->setStandardInputFile(QProcess::nullDevice());
    opener->setStandardOutputFile(QProcess::nullDevice());
    opener->setStandardErrorFile(QProcess::nullDevice());
    QObject::connect(opener, &QProcess::errorOccurred, opener, [opener, fallback](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            opener->deleteLater();
            fallback();
        }
    });
    QObject::connect(opener, &QProcess::finished, opener, [opener, fallback](int code, QProcess::ExitStatus status) {
        opener->deleteLater();
        if (!QCoreApplication::closingDown() && (code || status != QProcess::NormalExit)) fallback();
    });
    opener->start("xdg-open", {path});
    return true;
#else
    return QDesktopServices::openUrl(QUrl::fromLocalFile(path)) || fallback();
#endif
}

bool openCachedImage(const QImage& image, const QString& reader) {
    // The detached viewer inherits an open input handle. The temporary
    // name can disappear immediately, even if the viewer stays open.
    QTemporaryFile input;
    if (image.isNull() || !input.open() || !image.save(&input, "PNG") || !input.flush()) return false;
    QProcess viewer;
    viewer.setProgram(reader);
    viewer.setArguments({"--image", "--", "-"});
    viewer.setStandardInputFile(input.fileName());
    return viewer.startDetached();
}

bool openLink(const QUrl& url, const QString& folder, const QString& reader) {
    if (webUrl(url) || (url.isValid() && url.scheme() == "mailto"))
        return QProcess::startDetached("xdg-open", {url.toString(QUrl::FullyEncoded)});

    QFileInfo file(localPath(url, folder));
    static const QStringList documents{"md", "markdown", "mdown", "mkd", "txt"};
    if (!documents.contains(file.suffix().toLower())) return openImage(file, reader);
    if (!file.isFile()) return false;
    QStringList args{"--read"};
    if (url.hasFragment()) args << "--anchor=" + url.fragment(QUrl::FullyDecoded);
    args << "--" << file.absoluteFilePath();
    return QProcess::startDetached(reader, args);
}
}
