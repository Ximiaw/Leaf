module;
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QSaveFile>
#include <QtCore/QStringTokenizer>
#ifdef Q_OS_UNIX
#include <unistd.h>
#endif
#ifdef Q_OS_LINUX
#include <QtCore/QScopeGuard>
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#endif

export module leaf.document;
import std;

export namespace leaf {
// The saved source is independent of both views. A failed load or save leaves it intact.
class Document {
public:
    QString path() const { return path_; }
    QString target() const { return target_; }
    QString text() const { return source_; }
    QString eol() const {
        if (!endings_.isEmpty()) return "混合";
        if (newline_ == 'w') return "CRLF";
        if (newline_ == '\r') return "CR";
        if (newline_ == 'p') return "U+2029";
        return "LF";
    }
    bool changed() const;
    QString load(const QString& path);
    QString save(const QString& path, const QString& source,
                 const std::function<bool()>& confirmReplacement = {});

private:
    QString path_, target_, source_;
    QByteArray bytes_, endings_;
    char newline_ = '\n';

    void decode();
    QByteArray remap(const QString& source) const;
    QByteArray encode(const QString& source) const;
};
}

namespace leaf {
namespace {
constexpr auto bom = "\xef\xbb\xbf";
constexpr auto conflict = "文件已被移动、删除或修改。请重新打开或另存为其他文件。";

QString read(const QString& path, QByteArray& bytes) {
    if (!QFileInfo(path).isFile()) return "文件不存在或不是普通文件。";
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return file.errorString();
    bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) return file.errorString();
    return {};
}

bool matches(const QString& path, const QString& target, const QByteArray& snapshot) {
    QByteArray disk;
    return QFileInfo(path).canonicalFilePath() == target
        && read(target, disk).isEmpty() && disk == snapshot;
}
}

bool Document::changed() const {
    return !path_.isEmpty() && !matches(path_, target_, bytes_);
}

QString Document::load(const QString& path) {
    Document next;
    next.path_ = QFileInfo(path).absoluteFilePath();
    next.target_ = QFileInfo(path).canonicalFilePath();
    if (next.target_.isEmpty()) return "找不到文件，或没有访问权限。";
    if (auto error = read(next.target_, next.bytes_); !error.isEmpty()) return error;
    if (!next.bytes_.isValidUtf8()) return "文件不是有效的 UTF-8，已取消打开以免损坏原文。";
    next.decode();
    *this = std::move(next);
    return {};
}

// Keep one tag per boundary only for mixed files. Qt uses U+2029 for paragraph breaks.
void Document::decode() {
    source_ = QString::fromUtf8(bytes_); // Removes a single leading BOM.
    endings_.clear();
    if (!source_.contains('\r') && !source_.contains(QChar::ParagraphSeparator)) {
        const auto count = source_.count('\n');
        if (count) newline_ = '\n';
        return;
    }
    auto chars = source_.data();
    qsizetype out = 0;
    for (qsizetype i = 0; i < source_.size(); ++i) {
        const QChar c = chars[i];
        if (c == '\r' && i + 1 < source_.size() && chars[i + 1] == '\n') {
            endings_ += 'w';
            ++i;
        } else if (c == '\n' || c == '\r') {
            endings_ += c.toLatin1();
        } else if (c == QChar::ParagraphSeparator) {
            endings_ += 'p';
        } else {
            chars[out++] = c;
            continue;
        }
        chars[out++] = '\n';
    }
    source_.resize(out);
    qsizetype most = 0;
    for (const char tag : {'\n', 'w', '\r', 'p'}) {
        if (auto count = endings_.count(tag); count > most) {
            most = count;
            newline_ = tag;
        }
    }
    if (most == endings_.size()) endings_.clear();
}

// Only mixed files need anchors. Between unchanged unique lines, reuse existing
// endings in order and use the dominant ending for newly inserted boundaries.
QByteArray Document::remap(const QString& source) const {
    const auto count = source.count('\n');
    if (endings_.isEmpty()) return QByteArray(count, newline_);

    QHash<QStringView, qsizetype> lines;
    qsizetype i = 0;
    for (auto line : QStringView(source_).tokenize(u'\n')) {
        if (i == endings_.size()) break;
        lines.insert(line, lines.contains(line) ? -1 : i);
        ++i;
    }
    QByteArray result;
    result.reserve(count);
    qsizetype start = 0;
    auto fill = [&](qsizetype old, qsizetype now) {
        const auto common = std::min(old - start, now - result.size());
        result += QByteArrayView(endings_).sliced(start, common);
        result += QByteArray(now - result.size(), newline_);
    };
    i = 0;
    for (auto line : QStringView(source).tokenize(u'\n')) {
        if (i == count) break;
        if (auto old = lines.value(line, -1); old >= start) {
            fill(old, i);
            result += endings_[old];
            start = old + 1;
        }
        ++i;
    }
    fill(endings_.size(), count);
    return result;
}

QByteArray Document::encode(const QString& source) const {
    if (source == source_) return bytes_;
    QByteArray bytes = bytes_.startsWith(bom) ? bom : "";
    if (newline_ == '\n' && endings_.isEmpty()) return bytes + source.toUtf8();
    const auto endings = remap(source);
    QString output;
    output.reserve(source.size() + endings.size());
    qsizetype i = 0;
    for (auto c : source) {
        if (c != '\n') output += c;
        else switch (endings[i++]) {
            case 'w': output += "\r\n"; break;
            case 'p': output += QChar::ParagraphSeparator; break;
            case '\r': output += '\r'; break;
            default:
                // A CR followed by an LF would coalesce into one boundary.
                if (output.endsWith('\r')) output += '\r';
                output += '\n';
        }
    }
    return bytes + output.toUtf8();
}

QString Document::save(const QString& path, const QString& source,
                       const std::function<bool()>& confirmReplacement) {
    if (path.isEmpty()) return "请选择文件名。";
    if (source.contains('\r')) return "原始文本中有未规范化的回车符，已取消保存。";
    if (!source.isValidUtf16()) return "文本中有不完整的 Unicode 字符，已取消保存。";
    if (!bytes_.startsWith(bom) && source.startsWith(QChar::ByteOrderMark))
        return "开头的 U+FEFF 会被当成 BOM。请移除此字符后保存。";
    const QFileInfo file(path);
    const auto name = file.absoluteFilePath();
    const bool exists = file.exists();
    if (!exists && file.isSymbolicLink()) return "符号链接的目标不存在。";
    const auto target = exists ? file.canonicalFilePath()
                               : QDir(file.dir().canonicalPath()).filePath(file.fileName());
    if (target.isEmpty() || !QDir::isAbsolutePath(target)) return "无法确定目标目录。";

    QByteArray before;
    if (name == path_ || target == target_) {
        if (!exists || target != target_ || changed()) return conflict;
        before = bytes_;
    } else if (exists) {
        if (auto error = read(target, before); !error.isEmpty()) return error;
        // Only the bytes we read before asking the user may be replaced.
        if (!confirmReplacement || !confirmReplacement()) return "已取消覆盖。";
    }

    auto bytes = encode(source);
    if (!exists || bytes != before) {
        if (exists && (!file.isWritable() || !(file.permissions() &
                (QFile::WriteOwner | QFile::WriteGroup | QFile::WriteOther))))
            return "文件只读，请另存为其他文件。";

        // Replace the resolved file, never the symbolic link. No in-place fallback.
        QSaveFile output(target);
        output.setDirectWriteFallback(false);
        if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size()
                || !output.flush()) return output.errorString();
#ifdef Q_OS_UNIX
        if (::fsync(output.handle()) != 0) return "无法将文件同步到磁盘，已取消保存。";
#endif
#ifdef Q_OS_LINUX
        // Serialize Leaf's final checks without sidecar files where flock is supported.
        const int dir = ::open(QFile::encodeName(QFileInfo(target).absolutePath()),
                               O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        auto unlock = qScopeGuard([dir] { if (dir >= 0) ::close(dir); });
        if (dir >= 0 && ::flock(dir, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK)
            return "其他程序正在保存，请稍后重试。";
#endif
        // A watcher is only a UI hint. Re-read after staging, before atomic rename.
        const QFileInfo current(name);
        if (exists ? (current.permissions() != file.permissions() || !matches(name, target, before))
                   : (current.exists() || current.isSymbolicLink() ||
                      current.dir().canonicalPath() != QFileInfo(target).absolutePath()))
            return conflict;
        if (!output.commit()) return output.errorString();
    }
    path_ = name;
    target_ = target;
    if (bytes_ != bytes) {
        bytes_ = std::move(bytes);
        decode();
    }
    return {};
}
}
