module;
#include <QDir>
#include <QFileInfo>
#include <QProcess>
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

bool openLink(const QUrl& url, const QString& folder, const QString& reader) {
    if (webUrl(url) || (url.isValid() && url.scheme() == "mailto"))
        return QProcess::startDetached("xdg-open", {url.toString(QUrl::FullyEncoded)});

    QFileInfo file(localPath(url, folder));
    static const QStringList documents{"md", "markdown", "mdown", "mkd", "txt"};
    if (!documents.contains(file.suffix().toLower()) || !file.isFile()) return false;
    QStringList args{"--read"};
    if (url.hasFragment()) args << "--anchor=" + url.fragment(QUrl::FullyDecoded);
    args << "--" << file.absoluteFilePath();
    return QProcess::startDetached(reader, args);
}
}
