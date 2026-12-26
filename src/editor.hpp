#pragma once

#include <QFontDatabase>
#include <QDragEnterEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSyntaxHighlighter>

namespace leaf {

// Only paint the source. Qt maintains block states across edits, including
// changes that open or close a fence several paragraphs above the viewport.
class MarkdownColors final : public QSyntaxHighlighter {
    QTextCharFormat title, marker, code, link, strong, emphasis, deleted;
    const QRegularExpression fence{R"(^ {0,3}(`{3,}|~{3,})(.*)$)"};
    const QRegularExpression prefix{R"(^[ \t]*(?:#{1,6}(?=[ \t]|$)|>|(?:[-*+]|[0-9]{1,9}[.)])[ \t]+(?:\[[ xX]\])?))"};
    const QRegularExpression spans{
        R"((`[^`]+`)|(!?\[[^\[\]]*\]\([^()]*\))|(\*\*[^*]+\*\*|__[^_]+__)|(~~[^~]+~~)|(\*[^*]+\*|\b_[^_]+_\b))"};

    void highlightBlock(const QString &line) override {
        const int state = qMax(0, previousBlockState());
        setCurrentBlockState(state);
        if (line.isEmpty()) return;
        // Ordinary prose has neither block markers at the start nor inline
        // delimiters. Avoid three regex matches on each such paragraph.
        if (!state && line.front().isLetter() && !line.contains('`') &&
            !line.contains('[') && !line.contains('*') && !line.contains('_') &&
            !line.contains('~')) return;
        auto boundary = fence.match(line);
        if (state || boundary.hasMatch()) {
            if (boundary.hasMatch()) {
                const int size = int(boundary.capturedLength(1));
                const int kind = boundary.capturedView(1).front() == '~' ? 1 : 0;
                if (!state) setCurrentBlockState(size * 2 + kind);
                else if (state % 2 == kind && size >= state / 2 && boundary.capturedView(2).trimmed().isEmpty())
                    setCurrentBlockState(0);
            }
            setFormat(0, line.size(), code);
            return;
        }
        if (auto m = prefix.match(line); m.hasMatch()) {
            if (m.capturedView().trimmed().startsWith('#')) setFormat(0, line.size(), title);
            else setFormat(0, m.capturedLength(), marker);
        }

        // Bound inline decoration work on minified data and unbroken excerpts.
        if (line.size() > 16384) return;
        const QTextCharFormat *formats[] = {&code, &link, &strong, &deleted, &emphasis};
        auto it = spans.globalMatch(line);
        while (it.hasNext()) {
            auto m = it.next();
            setFormat(m.capturedStart(), m.capturedLength(), *formats[m.lastCapturedIndex() - 1]);
        }
    }

public:
    explicit MarkdownColors(QTextDocument *document) : QSyntaxHighlighter(document) {
        strong.setFontWeight(QFont::Bold);
        emphasis.setFontItalic(true);
        deleted.setFontStrikeOut(true);
        title.setFontWeight(QFont::Bold);
        theme(false);
    }

    void theme(bool dark) {
        title.setForeground(QColor(dark ? "#82c9ac" : "#28705c"));
        marker.setForeground(QColor(dark ? "#98aca3" : "#607b70"));
        code.setForeground(QColor(dark ? "#deb489" : "#995432"));
        link.setForeground(QColor(dark ? "#99bfdb" : "#376888"));
    }
};

class Editor final : public QPlainTextEdit {
    MarkdownColors syntax{document()};
    QWidget gutter{this};
    bool numbers = false;
    bool dark = false;
    int highlighted = -1;

    void sizeGutter() {
        int width = numbers ? 20 + fontMetrics().horizontalAdvance('9') *
                                   QString::number(blockCount()).size() : 0;
        if (viewportMargins().left() != width) setViewportMargins(width, 0, 0, 0);
        gutter.setGeometry(0, 0, width, height());
        gutter.setVisible(numbers);
    }

    bool eventFilter(QObject *object, QEvent *event) override {
        if (object != &gutter || event->type() != QEvent::Paint)
            return QPlainTextEdit::eventFilter(object, event);
        QPainter p(&gutter);
        p.fillRect(gutter.rect(), palette().base());
        p.setPen(QColor(dark ? "#89968f" : "#89948e"));
        auto block = firstVisibleBlock();
        qreal y = contentOffset().y();
        for (; block.isValid() && y < height(); block = block.next()) {
            auto size = blockBoundingRect(block);
            auto label = QString::number(block.blockNumber() + 1);
            p.drawText(QPointF(gutter.width() - 5 - fontMetrics().horizontalAdvance(label),
                               y + block.layout()->lineAt(0).ascent()), label);
            y += size.height();
        }
        return true;
    }

    void resizeEvent(QResizeEvent *event) override {
        QPlainTextEdit::resizeEvent(event);
        sizeGutter();
    }

    void showLine(bool force = false) {
        auto cursor = textCursor();
        int block = cursor.blockNumber();
        if (!force && block == highlighted) return;
        highlighted = block;
        QTextEdit::ExtraSelection row;
        row.cursor = cursor;
        row.cursor.clearSelection();
        row.format.setBackground(QColor(dark ? "#242d29" : "#f2f4ee"));
        row.format.setProperty(QTextFormat::FullWidthSelection, true);
        setExtraSelections({row});
    }

    bool continueLine(QTextCursor cursor) {
        static const QRegularExpression list{
            R"(^([ \t]*(?:>[ \t]*)*)(?:([-*+]|([0-9]{1,9})[.)])([ \t]+)(?:\[[ xX]\]([ \t]+))?)?)"};
        static const QRegularExpression indent{R"(^([ \t]*))"};
        auto line = cursor.block().text();
        auto m = (cursor.block().userState() > 0 ? indent : list).match(line);
        if (m.capturedLength() == 0 || cursor.positionInBlock() < m.capturedEnd()) return false;
        QString next = m.captured(1);
        if (m.hasCaptured(2)) {
            if (cursor.atBlockEnd() && line.size() == m.capturedEnd()) {
                cursor.setPosition(cursor.block().position() + next.size(), QTextCursor::KeepAnchor);
                cursor.removeSelectedText();
                return true;
            }
            if (m.hasCaptured(3)) {
                auto number = QString::number(m.captured(3).toInt() + 1);
                next += number.rightJustified(m.capturedLength(3), '0') + m.captured(2).back();
            } else next += m.captured(2);
            next += m.captured(4);
            if (m.hasCaptured(5)) next += "[ ]" + m.captured(5);
        }
        cursor.insertText('\n' + next);
        return true;
    }

    bool pair(QKeyEvent *event, QTextCursor cursor) {
        constexpr QStringView open = u"([{";
        constexpr QStringView close = u")]}";
        const int start = cursor.selectionStart(), end = cursor.selectionEnd();
        const QChar after = document()->characterAt(end);
        if (event->key() == Qt::Key_Backspace && start == end && start > 0) {
            int at = open.indexOf(document()->characterAt(start - 1));
            if (at < 0 || after != close[at]) return false;
            cursor.setPosition(start - 1);
            cursor.setPosition(end + 1, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            return true;
        }
        if (event->text().size() != 1) return false;
        QChar key = event->text().front();
        if (start == end && close.contains(key) && key == after) {
            moveCursor(QTextCursor::NextCharacter);
            return true;
        }
        int at = open.indexOf(key);
        if (at < 0 || (start == end && !after.isSpace() && !close.contains(after))) return false;
        cursor.beginEditBlock();
        cursor.setPosition(end);
        cursor.insertText(close[at]);
        cursor.setPosition(start);
        cursor.insertText(key);
        cursor.endEditBlock();
        cursor.setPosition(end + 1, QTextCursor::KeepAnchor);
        setTextCursor(cursor);
        return true;
    }

    void keyPressEvent(QKeyEvent *event) override {
        // Preedit text belongs exclusively to the platform input context.
        if (composing()) {
            event->accept();
            return;
        }
        if (!isReadOnly() && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
                    && !event->modifiers().testFlag(Qt::ShiftModifier) && !textCursor().hasSelection()
                    && continueLine(textCursor())) return;
            if (pair(event, textCursor())) return;
        }
        QPlainTextEdit::keyPressEvent(event);
    }

    void dragEnterEvent(QDragEnterEvent *event) override {
        if (event->mimeData()->hasUrls()) event->ignore();
        else QPlainTextEdit::dragEnterEvent(event);
    }

public:
    explicit Editor(QWidget *parent = nullptr) : QPlainTextEdit(parent) {
        setFrameShape(QFrame::NoFrame);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        document()->setDocumentMargin(10);
        gutter.installEventFilter(this);
        gutter.hide();
        connect(this, &QPlainTextEdit::blockCountChanged, &gutter, [this] { sizeGutter(); });
        connect(this, &QPlainTextEdit::updateRequest, &gutter, [this] { if (numbers) gutter.update(); });
        connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] { showLine(); });
    }

    bool composing() const { return !textCursor().block().layout()->preeditAreaText().isEmpty(); }

    void styleEditor(bool night, int pixelSize, bool lineNumbers) {
        numbers = lineNumbers;
        if (night != dark) {
            dark = night;
            syntax.theme(dark);
            syntax.rehighlight();
        }
        auto fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        fixed.setFamilies({fixed.family(), "Noto Sans Mono CJK SC", "Microsoft YaHei"});
        fixed.setPixelSize(pixelSize);
        setFont(fixed);
        setTabStopDistance(4 * fontMetrics().horizontalAdvance(' '));
        sizeGutter();
        showLine(true);
    }

    int topPosition() const {
        auto block = firstVisibleBlock();
        if (!block.isValid()) return 0;
        int line = verticalScrollBar()->value() - block.firstLineNumber();
        if (line <= 0 || line >= block.layout()->lineCount()) return block.position();
        return block.position() + block.layout()->lineAt(line).textStart();
    }

    void scrollToPosition(int offset) {
        offset = qBound(0, offset, document()->characterCount() - 1);
        auto block = document()->findBlock(offset);
        blockBoundingRect(block); // Materialize wrapped lines before locating the offset.
        auto line = block.layout()->lineForTextPosition(offset - block.position());
        verticalScrollBar()->setValue(block.firstLineNumber() + (line.isValid() ? line.lineNumber() : 0));
    }
};

} // namespace leaf
