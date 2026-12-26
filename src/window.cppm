module;
#include "editor.hpp"
#include "theme.hpp"
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileDialog>
#include <QFileSystemWatcher>
#include <QInputDialog>
#include <QInputMethod>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

export module leaf.window;
import std;
import leaf.document;
import leaf.reader;

export namespace leaf {
class Window final : public QWidget {
    Document file;
    QSettings settings;
    QFileSystemWatcher watcher;
    QTimer debounce;
    QStackedWidget* stack = new QStackedWidget(this);
    QWidget* sheet = new QWidget;
    Editor* editor = new Editor(sheet);
    Reader* reader = new Reader;
    QWidget* status = new QWidget(this);
    QWidget* search = new QWidget(this);
    QWidget* conflict = new QWidget(this);
    QLineEdit* query = new QLineEdit;
    QLineEdit* replacement = new QLineEdit;
    QLabel* feedback = new QLabel;
    QLabel* position = new QLabel;
    QToolButton *mode, *more, *zoom, *replaceOne, *replaceAll;
    Theme theme{settings};
    int pixels = qBound(12, settings.value("pixels", 19).toInt(), 36);
    bool numbers = settings.value("numbers", false).toBool();
    bool showStatus = settings.value("status", true).toBool();
    bool focus = false, loaded = true, stale = true;
    int savedTop = 0, savedScroll = 0;
    int priorStart = 0, priorEnd = 0;

    static QHBoxLayout* bar(QWidget* w) {
        auto row = new QHBoxLayout(w);
        row->setContentsMargins(12, 4, 12, 4);
        row->setSpacing(6);
        return row;
    }
    template<class F>
    QToolButton* button(QHBoxLayout* row, QString name, QString hint, F action) {
        auto b = new QToolButton;
        b->setAutoRaise(true);
        b->setText(name);
        b->setToolTip(hint);
        b->setAccessibleName(hint);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        row->addWidget(b);
        connect(b, &QToolButton::clicked, this, action);
        return b;
    }
    void updateTitle() {
        QString title = file.path().isEmpty() ? "未命名" : QFileInfo(file.path()).fileName();
        if (dirty()) title += " *";
        setWindowTitle(title + "  —  Leaf");
    }
    void updateStatus() {
        bool read = reading();
        status->setVisible(showStatus && !focus && !isFullScreen());
        mode->setText(read ? "阅读" : "编辑");
        mode->setToolTip(read ? "切换到源码编辑  Ctrl+E" : "切换到阅读  Ctrl+E");
        auto scroll = reader->verticalScrollBar();
        auto c = editor->textCursor();
        position->setText(read ? (scroll->maximum() > 0 ?
            QString::number(qRound(100.0 * scroll->value() / scroll->maximum())) + "%" : QString{})
            : QString("行 %1   列 %2     %3").arg(c.blockNumber()+1).arg(c.positionInBlock()+1).arg(file.eol()));
        zoom->setText(QString::number(read ? pixels : pixels-2) + " px");
    }
    void appearance() {
        bool night = theme.dark();
        QColor paper(night ? "#1c211f" : "#fcfbf8"), ink(night ? "#dedfda" : "#272e2b");
        QColor soft(night ? "#a0b1a8" : "#67776e"), accent(night ? "#82c9ac" : "#28705c");
        QColor line(night ? "#323c36" : "#e7e9e4"), shade(night ? "#2c3731" : "#ebefe9");
        auto p = qApp->palette();
        for (auto role : {QPalette::Window, QPalette::Base, QPalette::Button}) p.setColor(role, paper);
        for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(role, ink);
        p.setColor(QPalette::PlaceholderText, soft);
        p.setColor(QPalette::Highlight, night ? QColor("#365948") : QColor("#cbe3d6"));
        p.setColor(QPalette::HighlightedText, ink);
        setStyleSheet(QString(
            "QWidget#status{border-top:1px solid %1;}"
            "QWidget#search,QWidget#conflict{border-bottom:1px solid %1;}"
            "QToolButton,QLabel{font-size:13px;color:%2;}"
            "QToolButton{border:none;padding:3px 7px;border-radius:4px;}"
            "QToolButton:hover,QMenu::item:selected{background:%3;color:%4;}"
            "QToolButton#mode{color:%4;font-weight:600;}"
            "QToolButton#more{font-size:19px;padding:0 7px;}"
            "QLineEdit{border:1px solid %1;padding:4px;border-radius:3px;}"
            "QLineEdit:focus{border-color:%4;}"
            "QMenu{background:%5;color:%6;border:1px solid %1;padding:4px;}"
            "QMenu::item{padding:5px 22px;}QMenu::separator{height:1px;background:%1;margin:4px;}"
            "QScrollBar:vertical{background:transparent;width:10px;}"
            "QScrollBar::handle:vertical{background:%7;border-radius:3px;min-height:26px;margin:2px;}"
            "QScrollBar::handle:vertical:disabled{background:transparent;}"
            "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}"
            "QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical{background:none;}")
            .arg(line.name(),soft.name(),shade.name(),accent.name(),paper.name(),ink.name(),
                 night ? "#46534d" : "#cdd5cd"));
        // Replacing a Qt style sheet restores the previous widget palettes.
        // Apply the new colors after that step, including both viewports.
        setPalette(p);
        setAutoFillBackground(true);
        for (QAbstractScrollArea* area : {static_cast<QAbstractScrollArea*>(editor), static_cast<QAbstractScrollArea*>(reader)}) {
            area->setPalette(p);
            area->viewport()->setPalette(p);
        }
        query->setPalette(p);
        replacement->setPalette(p);
        reader->styleReader(night, pixels);
        editor->styleEditor(night, pixels-2, numbers);
        updateStatus();
    }
    void scale(int delta) {
        pixels = delta ? qBound(12, pixels + delta, 36) : 19;
        settings.setValue("pixels", pixels);
        appearance();
    }
    bool dirty() const { return loaded && editor->document()->isModified(); }
    QString source() const {
        if (!dirty()) return file.text();
        return editor->document()->toRawText().replace(QChar::ParagraphSeparator, '\n');
    }
    bool commitComposition() {
        if (editor->composing()) QApplication::inputMethod()->commit();
        return !editor->composing();
    }
    void watch() {
        auto paths = watcher.files() + watcher.directories();
        if (!paths.isEmpty()) watcher.removePaths(paths);
        if (file.path().isEmpty()) return;
        paths = {file.path(), file.target(), QFileInfo(file.path()).absolutePath(),
                 QFileInfo(file.target()).absolutePath()};
        paths.removeDuplicates();
        watcher.addPaths(paths);
    }
    void changed() {
        conflict->setVisible(file.changed());
        watch(); // A rename removes the file watch on Linux.
    }
    void chooseFile() {
        auto path = QFileDialog::getOpenFileName(this, "打开 Markdown", file.path(),
                  "Markdown (*.md *.markdown *.mdown *.mkd *.txt);;所有文件 (*)");
        if (!path.isEmpty()) open(path);
    }
    bool save(bool as = false) {
        if (!commitComposition()) return false;
        if (!as && !dirty() && !file.path().isEmpty()) return true;
        if (reading() && !switchMode()) return false;
        QString name = file.path();
        if (name.isEmpty() || as) {
            QFileDialog dialog(this, "另存为", name, "Markdown (*.md *.markdown);;所有文件 (*)");
            dialog.setAcceptMode(QFileDialog::AcceptSave);
            dialog.setOption(QFileDialog::DontConfirmOverwrite);
            dialog.setDefaultSuffix("md");
            if (!dialog.exec()) return false;
            name = dialog.selectedFiles().first();
        }
        bool moving = name != file.path();
        bool cancelled = false;
        auto confirm = [&] {
            cancelled = QMessageBox::question(this, "另存为", "要替换已有文件吗？\n" + name,
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes;
            return !cancelled;
        };
        if (auto error = file.save(name, source(), confirm); !error.isEmpty()) {
            if (cancelled) return false;
            changed();
            QMessageBox::warning(this, "未能保存", error + "\n当前编辑内容仍保留在窗口中。");
            return false;
        }
        if (moving) stale = true;
        watch();
        conflict->hide();
        editor->document()->setModified(false);
        updateTitle();
        updateStatus();
        return true;
    }
    bool canReplace() {
        if (!commitComposition()) return false;
        if (!dirty()) return true;
        QMessageBox box(QMessageBox::Question, "Leaf", "要保存对当前文档的修改吗？",
                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
        box.setDefaultButton(QMessageBox::Save);
        auto answer = box.exec();
        return answer == QMessageBox::Discard || (answer == QMessageBox::Save && save());
    }
    void focusDocument() {
        if (reading()) reader->setFocus();
        else editor->setFocus();
    }
    void dismissSearch() { search->hide(); focusDocument(); }
    void showSearch(bool replace) {
        if (replace && reading() && !switchMode()) return;
        QString selected = reading() ? reader->selectedText() : editor->textCursor().selectedText();
        if (!selected.isEmpty() && selected.size() < 256 && !selected.contains('\n')
                && !selected.contains(QChar::ParagraphSeparator)) query->setText(selected);
        replacement->setVisible(replace);
        replaceOne->setVisible(replace);
        replaceAll->setVisible(replace);
        feedback->clear();
        search->show();
        query->setFocus();
        query->selectAll();
    }
    void find(bool back = false, bool next = true) {
        auto term = query->text();
        feedback->clear();
        if (term.isEmpty()) return;
        bool ok;
        if (reading()) ok = reader->find(term, back, next);
        else {
            auto flags = back ? QTextDocument::FindBackward : QTextDocument::FindFlags{};
            auto doc = editor->document();
            auto cursor = editor->textCursor();
            int start = next ? (back ? cursor.selectionStart() : cursor.selectionEnd()) : editor->topPosition();
            auto found = doc->find(term, start, flags);
            if (found.isNull()) found = doc->find(term, back ? doc->characterCount()-1 : 0, flags);
            ok = !found.isNull();
            if (ok) editor->setTextCursor(found);
        }
        if (!ok) feedback->setText("未找到");
    }
    void replace(bool all) {
        QString term = query->text();
        if (reading() || term.isEmpty()) return;
        auto c = editor->textCursor();
        if (!all) {
            if (c.hasSelection() && c.selectedText().compare(term, Qt::CaseInsensitive) == 0)
                c.insertText(replacement->text());
            find();
            return;
        }
        int count = 0;
        c.beginEditBlock();
        int pos = 0;
        for (;;) {
            auto hit = editor->document()->find(term, pos);
            if (hit.isNull()) break;
            hit.insertText(replacement->text());
            pos = hit.position();
            ++count;
        }
        c.endEditBlock();
        feedback->setText(QString("已替换 %1 处").arg(count));
    }
    void goTo() {
        if (reading() && !switchMode()) return;
        bool ok;
        int line = QInputDialog::getInt(this, "跳转到行", "行号", editor->textCursor().blockNumber()+1,
                                        1, editor->blockCount(), 1, &ok);
        if (ok) {
            editor->setTextCursor(QTextCursor(editor->document()->findBlockByNumber(line-1)));
            editor->centerCursor();
            dismissSearch();
        }
    }
    void fullScreen() {
        if (isFullScreen()) showNormal();
        else showFullScreen();
        updateStatus();
    }
    void escape() {
        if (search->isVisible()) dismissSearch();
        else if (focus) { focus = false; updateStatus(); }
        else if (isFullScreen()) fullScreen();
        else if (reading()) reader->select(0, 0);
    }
    void newWindow() {
        auto w = new Window;
        w->setAttribute(Qt::WA_DeleteOnClose);
        w->show();
    }
    void menu(QPoint point, bool context) {
        std::unique_ptr<QMenu> m(context && !reading() ? editor->createStandardContextMenu() : new QMenu(this));
        if (context && reading()) {
            m->addAction("复制\tCtrl+C", reader, &Reader::copy)->setEnabled(reader->selectionEnd() != reader->selectionStart());
            m->addAction("全选\tCtrl+A", reader, &Reader::selectAll);
        }
        if (context) m->addSeparator();
        m->addAction(reading() ? "编辑源码\tCtrl+E" : "阅读\tCtrl+E", this, [this]{ switchMode(); });
        m->addAction("查找\tCtrl+F", this, [this]{ showSearch(false); });
        m->addAction("替换\tCtrl+H", this, [this]{ showSearch(true); });
        m->addAction("跳转到行\tCtrl+G", this, &Window::goTo);
        m->addSeparator();
        m->addAction("新建窗口\tCtrl+N", this, &Window::newWindow);
        m->addAction("打开…\tCtrl+O", this, &Window::chooseFile);
        m->addAction("保存\tCtrl+S", this, [this]{ save(); });
        m->addAction("另存为…\tCtrl+Shift+S", this, [this]{ save(true); });
        m->addSeparator();
        auto view = m->addMenu("显示");
        auto toggle = [view](QString label, bool enabled, auto fn) {
            auto item = view->addAction(label, fn);
            item->setCheckable(true);
            item->setChecked(enabled);
        };
        QStringList themes = {"跟随系统", "浅色", "深色"};
        for (int i = 0; i < themes.size(); ++i)
            toggle(themes[i], i == theme.selected(), [this,i] { theme.select(i); });
        view->addSeparator();
        toggle("显示行号", numbers, [this]{ numbers = !numbers; settings.setValue("numbers", numbers); appearance(); });
        toggle("状态栏", showStatus, [this]{ showStatus = !showStatus; settings.setValue("status", showStatus); updateStatus(); });
        toggle("专注模式\tF8", focus, [this]{ focus = !focus; updateStatus(); });
        view->addAction("全屏\tF11", this, &Window::fullScreen);
        view->addSeparator();
        view->addAction("放大\tCtrl++", this, [this]{ scale(1); });
        view->addAction("缩小\tCtrl+-", this, [this]{ scale(-1); });
        view->addAction("默认字号\tCtrl+0", this, [this]{ scale(0); });
        m->addAction("关闭\tCtrl+W", this, &QWidget::close);
        m->exec(point);
    }

    void shortcuts() {
        auto bind = [this](const char* seq, auto fn) { new QShortcut(QKeySequence(seq), this, fn); };
        bind("Ctrl+N", [this]{ newWindow(); });
        bind("Ctrl+O", [this]{ chooseFile(); });
        bind("Ctrl+S", [this]{ save(); });
        bind("Ctrl+Shift+S", [this]{ save(true); });
        bind("Ctrl+E", [this]{ switchMode(); });
        bind("Ctrl+F", [this]{ showSearch(false); });
        bind("Ctrl+H", [this]{ showSearch(true); });
        bind("Ctrl+G", [this]{ goTo(); });
        bind("Ctrl+W", [this]{ close(); });
        bind("Ctrl++", [this]{ scale(1); });
        bind("Ctrl+=", [this]{ scale(1); });
        bind("Ctrl+-", [this]{ scale(-1); });
        bind("Ctrl+0", [this]{ scale(0); });
        bind("F11", [this]{ fullScreen(); });
        bind("F8", [this]{ focus = !focus; updateStatus(); });
        bind("F3", [this]{ find(); });
        bind("Shift+F3", [this]{ find(true); });
        bind("Esc", [this]{ escape(); });
    }
    void wire() {
        connect(query, &QLineEdit::textEdited, this, [this] { find(false, false); });
        connect(query, &QLineEdit::returnPressed, this, [this] { find(); });
        connect(replacement, &QLineEdit::returnPressed, this, [this] { replace(false); });
        connect(editor, &QPlainTextEdit::cursorPositionChanged, this, [this]{ updateStatus(); });
        connect(editor, &QPlainTextEdit::modificationChanged, this, [this]{ updateTitle(); });
        connect(editor, &QPlainTextEdit::textChanged, this, [this]{ stale = true; });
        auto scroll = reader->verticalScrollBar();
        connect(scroll, &QScrollBar::valueChanged, this, [this]{ updateStatus(); });
        connect(scroll, &QScrollBar::rangeChanged, this, [this]{ updateStatus(); });
        theme.watch([this] { appearance(); });
        for (QAbstractScrollArea* area : {static_cast<QAbstractScrollArea*>(reader), static_cast<QAbstractScrollArea*>(editor)}) {
            area->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(area, &QWidget::customContextMenuRequested, this,
                    [this,area](QPoint p){ menu(area->viewport()->mapToGlobal(p), true); });
            area->viewport()->installEventFilter(this);
        }
        debounce.setSingleShot(true);
        debounce.setInterval(180);
        connect(&watcher, &QFileSystemWatcher::fileChanged, this, [this]{ debounce.start(); });
        connect(&watcher, &QFileSystemWatcher::directoryChanged, this, [this]{ debounce.start(); });
        connect(&debounce, &QTimer::timeout, this, [this]{ changed(); });
    }
    bool eventFilter(QObject* obj, QEvent* event) override {
        if (event->type() == QEvent::Wheel) {
            auto wheel = static_cast<QWheelEvent*>(event);
            if (wheel->modifiers() & Qt::ControlModifier) {
                scale(wheel->angleDelta().y() > 0 ? 1 : -1);
                return true;
            }
        }
        return QWidget::eventFilter(obj, event);
    }
    void closeEvent(QCloseEvent* e) override {
        if (!canReplace()) { e->ignore(); return; }
        if (!isFullScreen()) settings.setValue("geometry", saveGeometry());
        e->accept();
    }
    void dragEnterEvent(QDragEnterEvent* e) override {
        auto urls = e->mimeData()->urls();
        if (urls.size() == 1 && urls.first().isLocalFile()) e->acceptProposedAction();
    }
    void dropEvent(QDropEvent* e) override {
        auto urls = e->mimeData()->urls();
        if (urls.size() == 1 && urls.first().isLocalFile() && open(urls.first().toLocalFile()))
            e->acceptProposedAction();
    }
    void switchToReader(int top) {
        bool rebuilt = stale;
        if (stale) {
            reader->render(source(), file.path().isEmpty() ? QString() : QFileInfo(file.path()).absolutePath());
            stale = false;
        }
        stack->setCurrentWidget(reader);
        if (rebuilt || top != savedTop || reader->verticalScrollBar()->value() != savedScroll)
            reader->positionAt(top);
        auto c = editor->textCursor();
        priorStart = reader->fromSource(c.selectionStart());
        priorEnd = reader->fromSource(c.selectionEnd());
        reader->select(priorStart, priorEnd);
        savedScroll = reader->verticalScrollBar()->value();
        savedTop = top;
    }
    bool switchToEditor() {
        // --edit and a new file must not inherit a previous reader's selection.
        bool direct = !loaded && stale;
        if (!loaded) {
            const auto text = file.text();
            if (text.contains(QChar(0xfdd0)) || text.contains(QChar(0xfdd1))) {
                QMessageBox::warning(this, "仅供阅读", "文件含 Qt 的保留字符，无法无损编辑。");
                return false;
            }
            editor->setPlainText(text);
            editor->document()->setModified(false);
            if (editor->document()->toRawText().replace(QChar::ParagraphSeparator, '\n') != text) {
                QMessageBox::warning(this, "仅供阅读", "编辑器无法无损载入此文件。");
                return false;
            }
            loaded = true;
            stale = direct;
        }
        if (direct) {
            stack->setCurrentWidget(sheet);
            return true;
        }
        bool moved = savedScroll != reader->verticalScrollBar()->value();
        int top = moved ? reader->sourceTop() : savedTop;
        int a = reader->selectionStart(), b = reader->selectionEnd();
        stack->setCurrentWidget(sheet);
        auto cursor = editor->textCursor();
        auto clamp = [this](int pos) { return qBound(0, pos, editor->document()->characterCount()-1); };
        if (a != b && (a != priorStart || b != priorEnd)) {
            int start = clamp(reader->toSource(a)), end = clamp(reader->toSource(b-1)+1);
            cursor.setPosition(start);
            // Never replace hidden Markdown syntax just because its rendered
            // neighbors were selected together.
            if (end > start && end-start == b-a) {
                cursor.setPosition(end, QTextCursor::KeepAnchor);
                if (cursor.selectedText().replace(QChar::ParagraphSeparator, '\n') != reader->selectedText())
                    cursor.setPosition(start);
            }
            editor->setTextCursor(cursor);
        } else if (a == b && (moved || priorStart != priorEnd)) {
            if (moved) cursor.setPosition(clamp(top));
            else cursor.clearSelection();
            editor->setTextCursor(cursor);
        }
        editor->scrollToPosition(top);
        if (cursor.hasSelection() && moved) {
            auto bottom = editor->cursorForPosition(editor->viewport()->rect().bottomRight());
            if (cursor.selectionEnd() <= editor->topPosition() || cursor.selectionStart() > bottom.position()) {
                cursor.setPosition(clamp(top));
                editor->setTextCursor(cursor);
                editor->scrollToPosition(top);
            }
        }
        savedTop = editor->topPosition();
        savedScroll = reader->verticalScrollBar()->value();
        return true;
    }

public:
    Window() {
        setAcceptDrops(true);
        setMinimumSize(420, 280);
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(0);
        auto editLayout = new QHBoxLayout(sheet);
        editLayout->setContentsMargins(14, 14, 14, 8);
        editLayout->addWidget(editor);
        stack->addWidget(sheet);
        stack->addWidget(reader);
        layout->addWidget(conflict);
        layout->addWidget(search);
        layout->addWidget(stack, 1);
        layout->addWidget(status);
        editor->setObjectName("editor");
        reader->setObjectName("reader");
        status->setObjectName("status");
        search->setObjectName("search");
        conflict->setObjectName("conflict");
        auto bottom = bar(status);
        mode = button(bottom, "编辑", "切换模式  Ctrl+E", [this]{ switchMode(); });
        mode->setObjectName("mode");
        bottom->addStretch();
        bottom->addWidget(position);
        zoom = button(bottom, "", "恢复默认字号  Ctrl+0", [this]{ scale(0); });
        more = button(bottom, "⋯", "菜单", [this]{ menu(more->mapToGlobal(QPoint(0,0)), false); });
        more->setObjectName("more");
        auto row = bar(search);
        query->setPlaceholderText("查找");
        replacement->setPlaceholderText("替换为");
        row->addWidget(query, 1);
        row->addWidget(replacement, 1);
        button(row, "↑", "上一个  Shift+F3", [this]{ find(true); });
        button(row, "↓", "下一个  F3", [this]{ find(); });
        replaceOne = button(row, "替换", "替换当前匹配", [this]{ replace(false); });
        replaceAll = button(row, "全部", "替换全部匹配", [this]{ replace(true); });
        row->addWidget(feedback);
        button(row, "×", "关闭查找  Esc", [this]{ dismissSearch(); });
        search->hide();
        auto warning = bar(conflict);
        warning->addWidget(new QLabel("磁盘文件已变更或移走"), 1);
        button(warning, "重新打开", "读取磁盘内容", [this]{ open(file.path(), !reading()); });
        button(warning, "另存为", "保留当前内容", [this]{ save(true); });
        button(warning, "×", "暂时忽略", [this]{ conflict->hide(); });
        conflict->hide();
        resize(950, 760);
        restoreGeometry(settings.value("geometry").toByteArray());
        editor->document()->setModified(false);
        shortcuts();
        wire();
        updateTitle();
        appearance();
        editor->setFocus();
    }
    bool reading() const { return stack->currentWidget() == reader; }
    void goToAnchor(const QString& name) { reader->goToAnchor(name); }
    bool open(QString path, bool edit = false) {
        if (!canReplace()) return false;
        if (auto error = file.load(path); !error.isEmpty()) {
            QMessageBox::warning(this, "未能打开", path + "\n" + error);
            return false;
        }
        search->hide();
        conflict->hide();
        editor->clear();
        loaded = false;
        stale = true;
        savedTop = savedScroll = priorStart = priorEnd = 0;
        if (edit) reader->render({}, {}); // Cancel downloads for the previous file.
        if (!edit || !switchToEditor()) switchToReader(0);
        updateTitle();
        updateStatus();
        watch();
        focusDocument();
        return true;
    }
    bool switchMode() {
        if (!commitComposition()) return false;
        if (reading()) {
            if (!switchToEditor()) return false;
        } else switchToReader(editor->topPosition());
        updateStatus();
        dismissSearch();
        return true;
    }
};
}
