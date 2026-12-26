#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>
#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

import leaf.document;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

namespace {
void writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    expect(file.open(QIODevice::WriteOnly));
    expect(file.write(bytes) == bytes.size());
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    expect(file.open(QIODevice::ReadOnly));
    return file.readAll();
}

UTest roundTrip{"UTF-8, BOM, whitespace, mixed endings and unknown syntax", [] {
    QTemporaryDir dir;
    const auto path = dir.filePath("原始文件.md");
    const QByteArray bytes = "\xef\xbb\xbf---\r\ntitle: 测试\r\n---\r\n\r\n"
                             "  [[未知]]\t  \n空\u00a0格\u2028下一行\u2029正文\r尾";
    writeFile(path, bytes);
    QFile file(path);
    expect(file.open(QIODevice::ReadWrite));
    const auto date = QDateTime::fromSecsSinceEpoch(1000000000);
    expect(file.setFileTime(date, QFileDevice::FileModificationTime));
    file.close();
    leaf::Document doc;
    expect(doc.load(path).isEmpty());
    expect(doc.text() == "---\ntitle: 测试\n---\n\n  [[未知]]\t  \n空\u00a0格\u2028下一行\n正文\n尾");
    expect(doc.save(path, doc.text()).isEmpty());
    expect(readFile(path) == bytes);
    expect(QFileInfo(path).lastModified() == date);
    expect(doc.save(path, doc.text().replace("正文", "更新")).isEmpty());
    expect(readFile(path) == QByteArray(bytes).replace("正文", "更新"));
    expect(!doc.changed());
}};

UTest newlines{"line additions, deletions, empty files and final newline", [] {
    QTemporaryDir dir;
    const auto path = dir.filePath("end.md");
    leaf::Document doc;
    expect(doc.save(path, "").isEmpty());
    expect(QFileInfo(path).size() == 0);
    for (auto end : {"\n", "\r\n", "\r"}) {
        writeFile(path, QByteArray("甲") + end);
        expect(doc.load(path).isEmpty());
        expect(doc.save(path, "甲\n乙\n\n").isEmpty());
        expect(readFile(path) == QByteArray("甲") + end + "乙" + end + end);
        expect(doc.save(path, "甲\n乙").isEmpty());
        expect(readFile(path) == QByteArray("甲") + end + "乙");
    }
    writeFile(path, "A\r\nB\r\nC\nD");
    expect(doc.load(path).isEmpty());
    expect(doc.save(path, "A\nB\n新增\nC\nD").isEmpty());
    expect(readFile(path) == "A\r\nB\r\n新增\r\nC\nD");
    expect(doc.save(path, "A\nC\nD").isEmpty());
    expect(readFile(path) == "A\r\nC\nD");
    expect(doc.save(path, "A\n新\nC\n末").isEmpty());
    expect(readFile(path) == "A\r\n新\nC\n末");
    writeFile(path, "1\r2\n3");
    expect(doc.load(path).isEmpty());
    expect(doc.save(path, "1\n\n3").isEmpty());
    expect(doc.load(path).isEmpty());
    expect(doc.text() == "1\n\n3");
}};

UTest conflict{"same-size external edit, deletion and explicit Save As", [] {
    QTemporaryDir dir;
    const auto path = dir.filePath("note.md"), copy = dir.filePath("copy.md");
    leaf::Document doc;
    expect(doc.save(path, "甲").isEmpty());
    writeFile(path, "乙");
    expect(doc.changed());
    expect(!doc.save(path, "丙", []{ return true; }).isEmpty());
    expect(readFile(path) == "乙");
    expect(doc.text() == "甲");
    expect(QFile::rename(path, copy));
    expect(doc.changed());
    expect(!doc.save(path, "丙").isEmpty());
    expect(!QFile::exists(path));
    expect(!doc.save(copy, "丙").isEmpty());
    expect(readFile(copy) == "乙");
    expect(doc.save(copy, "丙", []{ return true; }).isEmpty());
    expect(readFile(copy) == "丙");
    expect(doc.path() == copy);
    expect(!doc.changed());
}};

UTest replacement{"a Save As destination changes while confirmation is open", [] {
    QTemporaryDir dir;
    const auto path = dir.filePath("old.md"), copy = dir.filePath("new.md");
    leaf::Document doc;
    expect(doc.save(path, "old").isEmpty());
    writeFile(copy, "before");
    expect(!doc.save(copy, "new", [&]{ writeFile(copy, "external"); return true; }).isEmpty());
    expect(readFile(copy) == "external");
    expect(doc.path() == path);
    expect(!doc.save(path, QString(QChar::ByteOrderMark) + "old").isEmpty());
    expect(readFile(path) == "old");
}};

UTest invalid{"failed load/save cannot discard a document", [] {
    QTemporaryDir dir;
    const auto path = dir.filePath("note.md"), invalid = dir.filePath("broken.md");
    leaf::Document doc;
    expect(doc.save(path, "original").isEmpty());
    writeFile(invalid, "abc\xe6\x9c");
    expect(!doc.load(invalid).isEmpty());
    expect(!doc.load(dir.path()).isEmpty());
    expect(!doc.save(dir.filePath("missing/new.md"), "new").isEmpty());
    expect(!doc.save(dir.path(), "new", []{ return true; }).isEmpty());
    expect(doc.text() == "original");
    expect(doc.path() == path);
    expect(readFile(path) == "original");
}};

#ifdef Q_OS_UNIX
UTest symlink{"save through symlink preserves permissions and detects re-targeting", [] {
    QTemporaryDir dir;
    const auto path = dir.filePath("note.md"), link = dir.filePath("link.md");
    writeFile(path, "a");
    expect(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));
    const auto permissions = QFileInfo(path).permissions();
    expect(QFile::link(path, link));
    leaf::Document doc;
    expect(doc.load(link).isEmpty());
    expect(doc.save(link, "b").isEmpty());
    expect(QFileInfo(link).isSymbolicLink());
    expect(QFileInfo(path).permissions() == permissions);
    expect(readFile(path) == "b");
    expect(QFile::setPermissions(path, QFile::ReadOwner));
    expect(!doc.save(link, "c").isEmpty());
    expect(readFile(path) == "b");
    const auto other = dir.filePath("other.md");
    expect(QFile::remove(link));
    expect(QFile::link(other, link));
    expect(!doc.save(link, "c").isEmpty());
    expect(!QFile::exists(other));
    writeFile(other, "b");
    expect(doc.changed());
    expect(!doc.save(link, "c", []{ return true; }).isEmpty());
    expect(readFile(other) == "b");
}};
#endif

#ifdef Q_OS_LINUX
UTest concurrent{"a simultaneous Leaf writer fails safely and can retry", [] {
    QTemporaryDir dir;
    const auto path = dir.filePath("note.md");
    leaf::Document doc;
    expect(doc.save(path, "first").isEmpty());
    int lock = ::open(QFile::encodeName(dir.path()), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    expect(lock >= 0 && ::flock(lock, LOCK_EX | LOCK_NB) == 0);
    expect(!doc.save(path, "second").isEmpty());
    expect(::close(lock) == 0);
    expect(readFile(path) == "first");
    expect(doc.save(path, "second").isEmpty());
    expect(readFile(path) == "second");
}};

UTest partial{"an interrupted write leaves the original file intact", [] {
    QTemporaryDir dir;
    const auto path = dir.filePath("original.md");
    writeFile(path, "original");
    leaf::Document doc;
    expect(doc.load(path).isEmpty());
    // Simulate a short write without filling the host filesystem.
    const auto pid = fork();
    if (pid == 0) {
        const rlimit limit{32, 32};
        signal(SIGXFSZ, SIG_IGN);
        if (setrlimit(RLIMIT_FSIZE, &limit) != 0) _exit(2);
        auto error = doc.save(path, QString(32768, 'a'));
        _exit(!error.isEmpty() && doc.text() == "original" ? 0 : 1);
    }
    expect(pid > 0);
    int status = -1;
    if (pid > 0) expect(waitpid(pid, &status, 0) == pid);
    expect(status == 0);
    expect(readFile(path) == "original");
}};
#endif
}
