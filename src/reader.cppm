module;
#include <QAbstractScrollArea>
#include <QApplication>
#include <QCache>
#include <QClipboard>
#include <QFileInfo>
#include <QFontDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <QTimer>
#include <QToolTip>
#include <QUrl>

export module leaf.reader;
import std;
import leaf.images;
import leaf.links;
import leaf.markdown;

export namespace leaf {

// The scroll range uses estimated heights until each block has actually been
// laid out. Only the small working set around the viewport holds glyphs.
class Reader final : public QAbstractScrollArea {
    struct Row {
        int block, begin, length, position, height = 0;
    };
    struct Run {
        int start;
        QRect rect;
        std::unique_ptr<QTextLayout> layout;
        int image = -1;
    };
    struct Page {
        std::vector<Run> runs;
        QRect box;
    };
    struct Target {
        enum Action { Follow, Load, View };
        QString url;
        Action action = Follow;
        bool operator==(const Target&) const = default;
    };
    QList<Block> blocks;
    QList<Row> rows;
    QList<int> sources;
    QString plain, folder;
    QCache<int, Page> pages{128};
    Pictures pictures;
    QList<int> sums;
    static constexpr int group = 128;
    int total = 0, width = 0, em = 19, anchor = 0, caret = 0;
    bool night = false;
    QColor ink, accent, faint, muted, surface;
    QFont body, fixed, heading;
    Target pressed;
    QTimer drag;
    QPoint pointer;

    int origin() const { return (viewport()->width() - width) / 2; }
    int scroll() const { return verticalScrollBar()->value(); }
    int margin() const { return 2 * em; }
    int indexAt(int pos) const {
        auto it = std::upper_bound(rows.cbegin(), rows.cend(), pos,
            [](int p, const Row& row) { return p < row.position; });
        return qMax(0, int(it - rows.cbegin()) - 1);
    }
    int yFor(int i) const {
        int y = margin();
        for (int j = 0; j < i / group; ++j) y += sums[j];
        for (int j = i / group * group; j < i; ++j) y += rows[j].height;
        return y;
    }
    int atY(int& y) const {
        y -= margin();
        int i = 0;
        for (int sum : sums) {
            if (y < sum || i + group >= rows.size()) break;
            i += group;
            y -= sum;
        }
        while (i + 1 < rows.size() && y >= rows[i].height) y -= rows[i++].height;
        return i;
    }
    void updateRange() {
        auto bar = verticalScrollBar();
        bar->setPageStep(viewport()->height());
        bar->setSingleStep(em * 2);
        bar->setRange(0, qMax(0, total + 2 * margin() - viewport()->height()));
    }
    void reflow(int pos) {
        pages.clear();
        width = qMax(80, qMin(38 * em, viewport()->width() - qMin(84, viewport()->width() / 9)));
        total = 0;
        sums.fill(0, (rows.size() + group - 1) / group);
        for (int i = 0; i < rows.size(); ++i) {
            auto& r = rows[i];
            auto& b = blocks[r.block];
            int lines = 1 + r.length / qMax(1, width / em);
            if (!b.spans.isEmpty() && (b.spans.front().flags & Image)) lines += 8;
            if (b.code) lines += QStringView(b.text).mid(r.begin, r.length).count('\n');
            r.height = lines * em * 17 / 10 + em;
            sums[i / group] += r.height;
            total += r.height;
        }
        updateRange();
        reveal(pos);
        viewport()->update();
    }
    QList<QTextLayout::FormatRange> codeColors(const QString& text, const QString& lang) const {
        static const QRegularExpression tokens(R"leaf((//[^\n]*|/\*[\s\S]*?\*/|#[^\n]*)|("(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')|\b(\d+(?:\.\d+)?|true|false|null|nullptr|None|True|False)\b|\b(auto|const|constexpr|class|struct|int|float|char|void|unsigned|bool|include|using|if|else|for|while|return|break|switch|case|try|catch|throw|public|private|let|fn|def|function|from|import|export|module|var|in|async|await|new|echo|SELECT|FROM|WHERE)\b)leaf");
        QList<QTextLayout::FormatRange> ranges;
        if (lang == "text" || lang == "plain") return ranges;
        const QColor colors[] = {muted, night ? "#b4cf90" : "#467344",
            night ? "#e7b47d" : "#a34e22", night ? "#b4a7ed" : "#6546a4"};
        auto it = tokens.globalMatch(text);
        while (it.hasNext()) {
            auto m = it.next();
            QTextCharFormat fmt;
            fmt.setForeground(colors[m.lastCapturedIndex()-1]);
            ranges.append({int(m.capturedStart()), int(m.capturedLength()), fmt});
        }
        return ranges;
    }

    int typeset(Page& p, const Block& b, int begin, int n, int x, int y, int w, int align) {
        QString text = b.text.mid(begin, n);
        auto font = b.code ? fixed : (b.heading ? heading : body);
        if (b.heading) {
            static const double scales[] = {1, 1.84, 1.45, 1.22, 1.1, 1, .94};
            font.setPixelSize(qRound(em * scales[b.heading]));
        } else if (b.columns) {
            font = heading;
            font.setPixelSize(qRound(em * .91));
            font.setWeight(b.header ? QFont::DemiBold : QFont::Normal);
        }
        auto layout = std::make_unique<QTextLayout>(QString(text).replace('\n', QChar::LineSeparator), font);
        layout->setCacheEnabled(true);
        QTextOption opts;
        opts.setTabStopDistance(em * 2.2);
        opts.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        opts.setAlignment(align < 0 ? Qt::AlignLeft : align == 0 ? Qt::AlignHCenter : Qt::AlignRight);
        layout->setTextOption(opts);
        QList<QTextLayout::FormatRange> formats;
        if (b.code) formats = codeColors(text, b.language);
        for (const auto& s : b.spans) {
            int first = qMax(begin, s.start), end = qMin(begin + n, s.start + s.length);
            if (first >= end) continue;
            QTextCharFormat f;
            if (s.flags & Mono) {
                f.setFont(fixed);
                f.setBackground(surface);
                f.setForeground(night ? QColor("#e6b790") : QColor("#984a2c"));
            }
            if (s.flags & Bold) f.setFontWeight(QFont::Bold);
            if (s.flags & Italic) f.setFontItalic(true);
            if (s.flags & Strike) f.setFontStrikeOut(true);
            if (s.flags & Link) {
                f.setForeground(accent);
                f.setFontUnderline(true);
            }
            if (s.flags & Note) f.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
            formats.append({first - begin, end - first, f});
        }
        layout->setFormats(formats);
        int height = 0;
        layout->beginLayout();
        for (;;) {
            auto line = layout->createLine();
            if (!line.isValid()) break;
            line.setLineWidth(qMax(10, w));
            int step = qMax(qCeil(line.height()), qRound(font.pixelSize() * (b.heading ? 1.4 : b.code ? 1.55 : 1.84)));
            line.setPosition({0., height + (step - line.height()) / 2});
            height += step;
        }
        layout->endLayout();
        p.runs.push_back({begin, QRect(x, y, w, height), std::move(layout)});
        return height;
    }

    // Paragraphs and table cells both allow text before and after each image.
    int contents(Page& p, const Block& b, int start, int end, int x, int y, int w, int align) {
        int top = y;
        for (int j = 0; j < b.spans.size(); ++j) {
            const auto& s = b.spans[j];
            if (s.start >= end) break;
            if (!(s.flags & Image) || s.start < start) continue;
            if (start < s.start) y += typeset(p, b, start, s.start-start, x, y, w, align);
            auto image = pictures.get(s.src, folder);
            QSize size(w, em*2);
            if (!image.isNull()) {
                size = image.size().scaled(image.size().boundedTo({w, em*32}), Qt::KeepAspectRatio);
                size = size.expandedTo({1, 1});
            }
            // Keep only the span index here so the pixel cache can evict the image.
            p.runs.push_back({s.start, QRect(QPoint(x + (w-size.width())/2, y), size), {}, j});
            y += size.height();
            start = s.start + s.length;
        }
        if (start < end || y == top) y += typeset(p, b, start, end-start, x, y, w, align);
        return y - top;
    }

    Page& page(int i) {
        if (auto found = pages.object(i)) return *found;
        auto& row = rows[i];
        const auto& b = blocks[row.block];
        auto p = new Page;
        int x = (b.quote + b.indent) * em * 3 / 2;
        if (!b.marker.isEmpty())
            x = qMax(x, QFontMetrics(heading).horizontalAdvance(b.marker) + em/2);
        x = qMin(width/2, x);
        int top = !row.begin && i && b.heading ? em : 0;
        if (!b.anchor.isEmpty() && i && blocks[rows[i-1].block].anchor.isEmpty()) top = em * 2;
        int y = top;
        if (b.columns) {
            int start = 0, cw = qMax(1, (width - x) / b.columns);
            for (int j = 0; j < b.columns; ++j) {
                int end = b.text.indexOf('\t', start);
                if (end < 0) end = b.text.size();
                int pad = qMin(em/2, cw/4);
                y = qMax(y, contents(*p, b, start, end, x + j*cw + pad, top + em/3,
                                     cw - 2*pad, b.align.value(j, -1)) + top + em*2/3);
                start = end + 1;
            }
        } else if (b.rule) {
            y += em;
        } else if (b.code) {
            y += em * 2 / 3;
            y += typeset(*p, b, row.begin, row.length, x + em, y, width-x-2*em, -1);
            y += em * 2 / 3;
        } else {
            y += contents(*p, b, row.begin, row.begin + row.length, x, y, width-x, -1);
        }
        p->box = QRect(x, top, width-x, y-top);
        int gap = b.columns ? 0 : b.indent ? em/5 : em*3/4;
        if (b.columns && (i + 1 == rows.size() || !blocks[rows[i+1].block].columns)) gap = em;
        if (row.begin + row.length < b.text.size()) gap = 0;
        int h = qMax(1, y + gap);
        total += h - row.height;
        sums[i/group] += h - row.height;
        row.height = h;
        pages.insert(i, p);
        return *p;
    }

    void drawImage(QPainter& painter, const Run& run, const Span& span) {
        if (!viewport()->rect().intersects(painter.worldTransform().mapRect(run.rect))) return;
        if (auto image = pictures.get(span.src, folder); !image.isNull()) {
            pictures.keepVisible(span.src, image, run.rect.size() * viewport()->devicePixelRatioF());
            painter.drawImage(run.rect, image);
            return;
        }
        QString label = span.alt.isEmpty() ? "图片未加载" : span.alt;
        painter.save();
        painter.fillRect(run.rect, surface);
        painter.setFont(body);
        if (webUrl(QUrl(span.src))) {
            painter.setPen(accent);
            if (!pictures.enabled()) label = "点击加载本文网络图片";
            else if (pictures.failed(span.src)) label = "加载失败，点击重试";
            else {
                label = "图片加载中…";
                pictures.request(span.src, [this] {
                    pages.clear(); // Replace placeholder sizes on the next paint.
                    viewport()->update();
                });
            }
            if (!span.alt.isEmpty()) label += " · " + span.alt;
        }
        painter.drawText(run.rect, Qt::AlignCenter,
                         painter.fontMetrics().elidedText(label, Qt::ElideRight, run.rect.width()));
        painter.restore();
    }

    void draw(QPainter& painter, int i) {
        const auto& r = rows[i];
        const auto& b = blocks[r.block];
        const auto& p = page(i);
        painter.setPen(b.quote ? muted : ink);
        if (b.quote) painter.fillRect(p.box.left()-em, p.box.top(), 3, p.box.height(), accent);
        if (!b.marker.isEmpty() && !r.begin) {
            painter.setFont(heading);
            painter.setPen(accent);
            painter.drawText(QRect(0, p.box.top(), p.box.left()-em/3, qRound(em*1.84)),
                             Qt::AlignRight | Qt::AlignVCenter, b.marker);
            painter.setPen(ink);
        }
        if (b.rule) painter.fillRect(0, em/2, width, 1, faint);
        if (!b.anchor.isEmpty() && p.box.top()) painter.fillRect(0, em, width/5, 1, faint);
        if (b.code || b.header) painter.fillRect(p.box, surface);
        if (b.columns) {
            auto box = p.box;
            painter.fillRect(box.left(), box.bottom(), box.width(), 1, faint);
            if (b.header) painter.fillRect(box.left(), box.top(), box.width(), 1, faint);
            for (int j = 0; j <= b.columns; ++j)
                painter.fillRect(box.left() + j*box.width()/b.columns, box.top(), 1, box.height(), faint);
        }

        for (const auto& run : p.runs) {
            if (run.layout) {
                QList<QTextLayout::FormatRange> selection;
                int start = r.position + run.start - r.begin;
                int a = qMax(0, qMin(anchor, caret) - start);
                int z = qMin(int(run.layout->text().size()), qMax(anchor, caret) - start);
                if (a < z) {
                    QTextCharFormat f;
                    f.setBackground(palette().highlight());
                    f.setForeground(palette().highlightedText());
                    selection.append({a,z-a,f});
                }
                run.layout->draw(&painter, run.rect.topLeft(), selection);
            } else drawImage(painter, run, b.spans[run.image]);
        }
    }

    int hit(QPoint point, Target* target = nullptr) {
        if (rows.isEmpty()) return 0;
        if (scroll() + point.y() >= total + margin()) return plain.size();
        int y = scroll() + point.y(), x = point.x() - origin();
        int i = atY(y);
        const auto& r = rows[i];
        const auto& b = blocks[r.block];
        const auto& p = page(i);
        int offset = r.begin;
        for (const auto& run : p.runs) {
            if (b.columns) {
                int cw = qMax(1, p.box.width() / b.columns);
                int column = qBound(0, (x - p.box.left()) / cw, b.columns-1);
                if ((run.rect.left() - p.box.left()) / cw != column) continue;
            }
            if (!run.layout) {
                if (target && run.rect.contains(x, y)) {
                    const auto& span = b.spans[run.image];
                    if (webUrl(QUrl(span.src)) && !pictures.loaded(span.src)) {
                        if (!pictures.enabled() || pictures.failed(span.src)) *target = {span.src, Target::Load};
                    } else if (span.flags & Link) target->url = span.url;
                    else *target = {span.src, Target::View};
                }
                offset = run.start + (y > run.rect.bottom());
                if (y <= run.rect.bottom()) break;
                continue;
            }
            for (int j = 0; j < run.layout->lineCount(); ++j) {
                auto line = run.layout->lineAt(j);
                if (y < run.rect.top() + line.y() + line.height()) {
                    int dx = x - run.rect.x();
                    offset = run.start + line.xToCursor(dx);
                    if (target && line.naturalTextRect().contains(dx, y - run.rect.top())) {
                        int idx = run.start + line.xToCursor(dx, QTextLine::CursorOnCharacter);
                        for (const auto& s : b.spans)
                            if ((s.flags & Link) && s.start <= idx && idx < s.start + s.length)
                                target->url = s.url;
                    }
                    return r.position + offset - r.begin;
                }
            }
            offset = run.start + run.layout->text().size();
        }
        return r.position + offset - r.begin;
    }

    void reveal(int pos, int inset = 0) {
        if (rows.isEmpty() || pos <= 0) { verticalScrollBar()->setValue(0); return; }
        int i = indexAt(pos);
        // Resolve the nearby heights before jumping so the target stays put.
        for (int j = i-1, h = 0; j >= 0 && h < inset; --j) {
            page(j);
            h += rows[j].height;
        }
        const auto& r = rows[i];
        int off = pos - r.position + r.begin, y = yFor(i);
        for (const auto& run : page(i).runs) {
            if (!run.layout) {
                if (run.start == off) { y += run.rect.y(); break; }
            } else if (off >= run.start && off <= run.start + run.layout->text().size()) {
                auto line = run.layout->lineForTextPosition(off - run.start);
                if (line.isValid()) y += run.rect.y() + qFloor(line.y());
                break;
            }
        }
        updateRange();
        verticalScrollBar()->setValue(y - inset);
    }
    void follow(const Target& target) {
        if (target.action == Target::Load) {
            pictures.enable(target.url);
            viewport()->update();
            return;
        }
        QUrl url(target.url);
        auto reader = QCoreApplication::applicationFilePath();
        if (target.action == Target::View) {
            bool ok = webUrl(url) ? openCachedImage(pictures.get(target.url, folder), reader)
                                  : openImage(QFileInfo(localPath(url, folder)), reader);
            if (!ok) QToolTip::showText(QCursor::pos(), "无法打开此图片", viewport());
        } else if (target.url.startsWith('#')) goToAnchor(url.fragment(QUrl::FullyDecoded));
        else if (!openLink(url, folder, reader))
            QToolTip::showText(QCursor::pos(), "无法打开此链接", viewport());
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(viewport());
        painter.fillRect(viewport()->rect(), palette().base());
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        if (rows.isEmpty()) return;
        int offset = scroll(), i = atY(offset);
        int y = -offset;
        while (i < rows.size() && y < viewport()->height()) {
            painter.save();
            painter.translate(origin(), y);
            draw(painter, i);
            painter.restore();
            y += rows[i++].height;
        }
        pictures.finishPaint();
        updateRange();
    }
    void resizeEvent(QResizeEvent* event) override {
        int pos = topPosition();
        QAbstractScrollArea::resizeEvent(event);
        reflow(pos);
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) return;
        pressed = {};
        caret = hit(e->pos(), &pressed);
        if (!(e->modifiers() & Qt::ShiftModifier)) anchor = caret;
        viewport()->update();
    }
    void mouseDoubleClickEvent(QMouseEvent* e) override {
        if (plain.isEmpty()) return;
        int at = hit(e->pos());
        QTextBoundaryFinder word(QTextBoundaryFinder::Word, plain);
        word.setPosition(at);
        anchor = word.isAtBoundary() ? at : qMax(0, int(word.toPreviousBoundary()));
        caret = qMax(anchor, int(word.toNextBoundary()));
        viewport()->update();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        pointer = e->pos();
        Target target;
        int pos = hit(pointer, &target);
        viewport()->setCursor(target.url.isEmpty() ? Qt::IBeamCursor : Qt::PointingHandCursor);
        if (e->buttons() & Qt::LeftButton) {
            caret = pos;
            if (!viewport()->rect().contains(pointer)) drag.start();
            else drag.stop();
            viewport()->update();
        }
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        drag.stop();
        if (e->button() == Qt::LeftButton && !pressed.url.isEmpty() && caret == anchor) {
            Target target;
            hit(e->pos(), &target);
            if (target == pressed) follow(target);
        }
        pressed = {};
    }
    void keyPressEvent(QKeyEvent* e) override {
        if (e->matches(QKeySequence::Copy)) copy();
        else if (e->matches(QKeySequence::SelectAll)) selectAll();
        else if (e->key() == Qt::Key_Home) verticalScrollBar()->setValue(0);
        else if (e->key() == Qt::Key_End) {
            for (int i = rows.size()-1, h = 0; i >= 0 && h < viewport()->height(); --i) {
                page(i);
                h += rows[i].height;
            }
            updateRange();
            verticalScrollBar()->setValue(verticalScrollBar()->maximum());
        }
        else if (e->key() == Qt::Key_Space)
            verticalScrollBar()->triggerAction(e->modifiers() & Qt::ShiftModifier ?
                QAbstractSlider::SliderPageStepSub : QAbstractSlider::SliderPageStepAdd);
        else QAbstractScrollArea::keyPressEvent(e);
    }

public:
    explicit Reader(QWidget* parent = nullptr) : QAbstractScrollArea(parent) {
        setFrameShape(QFrame::NoFrame);
        // A disappearing scroll bar must not reflow the page being measured.
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
        setFocusPolicy(Qt::StrongFocus);
        viewport()->setMouseTracking(true);
        drag.setInterval(40);
        connect(&drag, &QTimer::timeout, this, [this] {
            int dy = pointer.y() - qBound(0, pointer.y(), viewport()->height());
            verticalScrollBar()->setValue(scroll() + qBound(-80, dy, 80));
            caret = hit(pointer);
            viewport()->update();
        });
        styleReader(false, 19);
    }
    void styleReader(bool dark, int pixels) {
        night = dark;
        ink = night ? "#dedfda" : "#272e2b";
        muted = night ? "#acb9b0" : "#53675e";
        accent = night ? "#82c9ac" : "#28705c";
        faint = night ? "#414e47" : "#d9e1da";
        surface = night ? "#262f2b" : "#eff2ee";
        // A color change invalidates text formats, but not measured heights,
        // selection offsets, scroll position or downloaded images.
        if (body.pixelSize() == pixels) {
            pages.clear();
            viewport()->update();
            return;
        }
        int pos = topPosition();
        em = pixels;
        body.setFamilies({"Source Serif 4", "Georgia", "Noto Serif CJK SC", "SimSun", "serif"});
        body.setPixelSize(em);
        heading.setFamilies({"Inter", "Noto Sans CJK SC", "Microsoft YaHei", "sans-serif"});
        heading.setPixelSize(em);
        heading.setWeight(QFont::DemiBold);
        fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        fixed.setPixelSize(qRound(em * .85));
        reflow(pos);
    }

    void render(const QString& text, const QString& dir) {
        blocks = parse(text);
        folder = dir;
        anchor = caret = 0;
        pressed = {};
        pictures.reset();
        rows.clear();
        sources.clear();
        plain.clear();
        plain.reserve(text.size());
        for (int i = 0; i < blocks.size(); ++i) {
            const auto& b = blocks[i];
            if (i) plain += '\n';
            sources.append(rows.size());
            // Cap the layout cost of a single giant paragraph, but never
            // insert the visual split into searchable or copied text.
            int n = b.text.size(), start = 0;
            std::optional<QTextBoundaryFinder> breaks;
            if (n > 4096 && !b.columns)
                breaks.emplace(QTextBoundaryFinder::Grapheme, b.text);
            do {
                int end = n;
                if (breaks && n-start > 4096) {
                    breaks->setPosition(start + 4096);
                    end = breaks->toPreviousBoundary();
                    if (end <= start) {
                        breaks->setPosition(start + 4096);
                        end = breaks->toNextBoundary();
                        if (end < 0) end = n;
                    }
                }
                rows.append({i, start, end-start, int(plain.size())+start});
                start = end;
            } while (start < n);
            plain += b.text;
        }
        auto bySource = [this](int a, int b) {
            return blocks[rows[a].block].source < blocks[rows[b].block].source;
        };
        // Footnote definitions can appear out of order.
        if (!std::is_sorted(sources.cbegin(), sources.cend(), bySource))
            std::stable_sort(sources.begin(), sources.end(), bySource);
        reflow(0);
    }

    int topPosition() {
        return rows.isEmpty() || !scroll() ? 0 : hit(QPoint(origin(), 1));
    }
    int toSource(int pos) const {
        if (rows.isEmpty()) return 0;
        const auto& r = rows[indexAt(pos)];
        const auto& b = blocks[r.block];
        int local = r.begin + pos - r.position, base = b.source;
        for (auto [at, src] : b.offsets) {
            if (at > local) break;
            base = src - at;
        }
        return base + local;
    }
    int fromSource(int pos) const {
        if (sources.isEmpty() || pos <= 0) return 0;
        auto it = std::upper_bound(sources.cbegin(), sources.cend(), pos, [this](int p, int i) {
            return p < blocks[rows[i].block].source;
        });
        const auto& row = rows[it == sources.cbegin() ? *it : *std::prev(it)];
        const auto& b = blocks[row.block];
        int base = b.source, limit = b.text.size();
        for (auto [at, src] : b.offsets) {
            if (src > pos) { limit = at; break; }
            base = src - at;
        }
        return row.position + qBound(0, pos - base, limit);
    }
    void positionAt(int src) { reveal(fromSource(src)); }
    void goToAnchor(const QString& name) {
        if (name.isEmpty()) { reveal(0); return; }
        for (int i = 0; i < rows.size(); ++i) {
            const auto& b = blocks[rows[i].block];
            if (b.anchor == name || (b.heading && b.text.toLower().replace(' ', '-') == name.toLower())) {
                reveal(rows[i].position);
                return;
            }
        }
    }
    int sourceTop() { return scroll() ? toSource(topPosition()) : 0; }
    int selectionStart() const { return qMin(anchor, caret); }
    int selectionEnd() const { return qMax(anchor, caret); }
    QString selectedText() const { return plain.mid(selectionStart(), selectionEnd()-selectionStart()); }
    void copy() const {
        if (anchor != caret) QApplication::clipboard()->setText(selectedText());
    }
    void selectAll() { anchor = 0; caret = plain.size(); viewport()->update(); }
    void select(int a, int b) { anchor = a; caret = b; viewport()->update(); }
    bool find(const QString& query, bool back, bool next) {
        if (query.isEmpty()) return false;
        int start = next && caret != anchor ? (back ? selectionStart() : selectionEnd()) : topPosition();
        int found = back && start ? plain.lastIndexOf(query, start-1, Qt::CaseInsensitive)
                                  : back ? -1 : plain.indexOf(query, start, Qt::CaseInsensitive);
        if (found < 0)
            found = back ? plain.lastIndexOf(query, -1, Qt::CaseInsensitive)
                         : plain.indexOf(query, 0, Qt::CaseInsensitive);
        if (found < 0) return false;
        select(found, found + query.size());
        reveal(found, viewport()->height()/3);
        return true;
    }
};
}
