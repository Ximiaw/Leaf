module;
#include <QList>
#include <QString>
#include <md4c.h>
extern "C" {
#include <entity.h>
}

export module leaf.markdown;
import std;

export namespace leaf {
enum Format { Bold = 1, Italic = 2, Strike = 4, Mono = 8, Link = 16, Image = 32, Note = 64 };

struct Span {
    int start = 0, length = 0, flags = 0;
    QString url, alt, src; // Link destination and image source can coexist.
};

struct Block {
    QString text;
    QList<Span> spans;
    int source = 0;
    int heading = 0, quote = 0, indent = 0;
    QString marker;
    bool code = false, rule = false;
    QString language;
    int columns = 0;
    bool header = false;
    QList<int> align;
    QString anchor;
    // Starts of runs where Markdown syntax changes the offset. The initial
    // {display position 0, absolute UTF-16 source position} is implicit.
    QList<QPair<int, int>> offsets;
};

QList<Block> parse(const QString& source);
}

module :private;
namespace leaf {
namespace {
QString decode(MD_TEXTTYPE type, const char* p, int n) {
    if (type == MD_TEXT_NULLCHAR) return QChar(QChar::ReplacementCharacter);
    if (type == MD_TEXT_SOFTBR) return " ";
    if (type == MD_TEXT_ENTITY) {
        if (p[1] == '#') {
            const bool hex = p[2] == 'x' || p[2] == 'X';
            const int skip = hex ? 3 : 2;
            auto cp = QByteArrayView(p + skip, n - skip - 1).toUInt(nullptr, hex ? 16 : 10);
            if (!cp || cp > 0x10ffff || QChar::isSurrogate(cp))
                return QChar(QChar::ReplacementCharacter);
            return QString(QChar::fromUcs4(cp));
        }
        if (auto e = entity_lookup(p, n)) {
            QString text(QChar::fromUcs4(e->codepoints[0]));
            if (e->codepoints[1]) text += QChar::fromUcs4(e->codepoints[1]);
            return text;
        }
    }
    return QString::fromUtf8(p, n);
}

QString attribute(const MD_ATTRIBUTE& attr) {
    QString value;
    for (int i = 0; attr.size && attr.substr_offsets[i] < attr.size; ++i) {
        const auto start = attr.substr_offsets[i];
        value += decode(attr.substr_types[i], attr.text + start, attr.substr_offsets[i+1] - start);
    }
    return value;
}

// MD4C returns most text as slices of the input. Walk the UTF-8 once, keeping
// sparse checkpoints for footnotes, which are emitted out of source order.
struct Input {
    const QString& source;
    QByteArray bytes = source.toUtf8();
    QList<int> checkpoints{0};
    int byte = 0, pos = 0;

    int position(int target) {
        constexpr int stride = 1024;
        const int i = qMin(target / stride, int(checkpoints.size()) - 1);
        if (target < byte || i * stride > byte) {
            byte = i * stride;
            pos = checkpoints[i];
        }
        while (byte < target) {
            unsigned char c = bytes.constData()[byte++];
            pos += (c < 0x80 || c >= 0xc0) + (c >= 0xf0);
            if (byte % stride == 0 && byte / stride == checkpoints.size())
                checkpoints.append(pos);
        }
        return pos;
    }

    int offset(const char* data) const {
        auto distance = reinterpret_cast<std::uintptr_t>(data)
                      - reinterpret_cast<std::uintptr_t>(bytes.constData());
        return distance < std::uintptr_t(bytes.size()) ? int(distance) : -1;
    }
};

struct Parser {
    Input input;
    QList<Block> blocks;
    QList<int> lists;
    QList<Span> styles;
    QString marker;
    int quote = 0, imageDepth = 0, next = 0;
    bool mapped = false;
    Block* current = nullptr;

    Block& start() {
        current = &blocks.emplaceBack();
        current->quote = quote;
        current->indent = lists.size();
        current->marker = std::exchange(marker, {});
        current->source = next;
        mapped = false;
        return *current;
    }

    void enter(MD_BLOCKTYPE type, void* data) {
        if (type != MD_BLOCK_TD && type != MD_BLOCK_TH)
            current = nullptr;
        switch (type) {
        case MD_BLOCK_QUOTE: ++quote; break;
        case MD_BLOCK_OL:
        case MD_BLOCK_UL:
            if (!marker.isEmpty()) start(); // empty parent item
            lists.append(type == MD_BLOCK_OL ? int(static_cast<MD_BLOCK_OL_DETAIL*>(data)->start) : -1);
            break;
        case MD_BLOCK_LI: {
            auto item = static_cast<MD_BLOCK_LI_DETAIL*>(data);
            auto& counter = lists.last();
            marker = counter < 0 ? QString("•") : QString::number(counter++) + '.';
            if (item->is_task) marker = item->task_mark == ' ' ? "☐" : "☑";
            break;
        }
        case MD_BLOCK_H: start().heading = static_cast<MD_BLOCK_H_DETAIL*>(data)->level; break;
        case MD_BLOCK_HR:
            while (next < input.source.size() && input.source[next].isSpace()) ++next;
            start().rule = true;
            break;
        case MD_BLOCK_CODE:
            start().code = true;
            current->language = attribute(static_cast<MD_BLOCK_CODE_DETAIL*>(data)->lang);
            break;
        case MD_BLOCK_FOOTNOTE_DEF: {
            auto def = static_cast<MD_BLOCK_FOOTNOTE_DEF_DETAIL*>(data);
            auto id = QString::number(def->id);
            int label = input.offset(def->label.text);
            if (label >= 2) next = input.position(label) - 2;
            start().anchor = "fn" + id;
            current->marker = "[" + id + "]";
            current->indent = 1;
            break;
        }
        case MD_BLOCK_P:
        case MD_BLOCK_HTML:
        case MD_BLOCK_TR: start(); break;
        case MD_BLOCK_TH:
        case MD_BLOCK_TD: {
            if (current->columns++) current->text += '\t';
            current->header = type == MD_BLOCK_TH;
            auto align = static_cast<MD_BLOCK_TD_DETAIL*>(data)->align;
            current->align.append(align == MD_ALIGN_RIGHT ? 1 : align == MD_ALIGN_CENTER ? 0 : -1);
            break;
        }
        default: break;
        }
    }

    void leave(MD_BLOCKTYPE type) {
        switch (type) {
        case MD_BLOCK_QUOTE: --quote; break;
        case MD_BLOCK_LI: if (!marker.isEmpty()) start(); break;
        case MD_BLOCK_OL:
        case MD_BLOCK_UL: lists.removeLast(); break;
        case MD_BLOCK_HTML:
        case MD_BLOCK_CODE:
            if (current->text.endsWith('\n')) current->text.chop(1);
            break;
        case MD_BLOCK_TH:
        case MD_BLOCK_TD: return;
        default: break;
        }
        current = nullptr;
    }

    void append(QStringView text, int at = -1) {
        if (imageDepth) {
            current->spans.last().alt += text;
            return;
        }
        // Tight list items have no explicit paragraph callbacks.
        auto& b = current ? *current : start();
        int start = b.text.size();
        if (at >= 0) {
            if (!mapped) {
                b.source = qMax(0, at - start);
                mapped = true;
            }
            int delta = b.source;
            if (!b.offsets.isEmpty()) delta = b.offsets.last().second - b.offsets.last().first;
            if (at != start + delta) b.offsets.append({start, at});
        }
        // Keep tabs unambiguous as table cell separators, including &#9;.
        if (b.columns && text.contains('\t')) b.text += text.toString().replace('\t', ' ');
        else b.text += text;
        if (!styles.isEmpty()) {
            Span span = styles.last();
            span.start = start;
            span.length = text.size();
            b.spans.append(std::move(span));
        }
    }

    void text(MD_TEXTTYPE type, const char* data, int n) {
        int byte = input.offset(data);
        if (byte < 0) {
            append(decode(type, data, n));
            return;
        }
        int at = input.position(byte);
        next = input.position(byte + n);
        auto raw = QStringView(input.source).sliced(at, next - at);
        if (type == MD_TEXT_ENTITY) append(decode(type, data, n), at);
        else append(raw, at);
    }

    void span(MD_SPANTYPE type, void* data) {
        if (imageDepth) { ++imageDepth; return; }
        Span style = styles.isEmpty() ? Span{} : styles.last();
        switch (type) {
        case MD_SPAN_STRONG: style.flags |= Bold; break;
        case MD_SPAN_EM: style.flags |= Italic; break;
        case MD_SPAN_DEL: style.flags |= Strike; break;
        case MD_SPAN_CODE: style.flags |= Mono; break;
        case MD_SPAN_A:
            style.flags |= Link;
            style.url = attribute(static_cast<MD_SPAN_A_DETAIL*>(data)->href);
            break;
        case MD_SPAN_FOOTNOTE_REF: {
            auto note = static_cast<MD_SPAN_FOOTNOTE_REF_DETAIL*>(data);
            auto id = QString::number(note->id);
            style.flags |= Link | Note;
            style.url = "#fn" + id;
            styles.append(style);
            int label = input.offset(note->label.text);
            int at = label >= 2 ? input.position(label) - 2 : next;
            append("[" + id + "]", at);
            next = label >= 2 ? input.position(label + note->label.size) + 1 : at + 2;
            return;
        }
        case MD_SPAN_IMG: {
            style.flags |= Image;
            style.src = attribute(static_cast<MD_SPAN_IMG_DETAIL*>(data)->src);
            styles.append(style);
            int at = input.source.indexOf(u"![", next);
            append(u"\ufffc", at);
            if (at >= 0) next = at + 2;
            imageDepth = 1;
            return;
        }
        default: break;
        }
        styles.append(style);
    }
};
}

QList<Block> parse(const QString& source) {
    Parser parser{{source}};
    MD_PARSER api{};
    api.flags = MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_TABLES | MD_FLAG_STRIKETHROUGH
              | MD_FLAG_TASKLISTS | MD_FLAG_FOOTNOTES;
    api.enter_block = [](MD_BLOCKTYPE t, void* d, void* p) {
        static_cast<Parser*>(p)->enter(t, d);
        return 0;
    };
    api.leave_block = [](MD_BLOCKTYPE t, void*, void* p) {
        static_cast<Parser*>(p)->leave(t);
        return 0;
    };
    api.enter_span = [](MD_SPANTYPE t, void* d, void* p) {
        static_cast<Parser*>(p)->span(t, d);
        return 0;
    };
    api.leave_span = [](MD_SPANTYPE, void*, void* p) {
        auto& parser = *static_cast<Parser*>(p);
        if (!parser.imageDepth || !--parser.imageDepth) parser.styles.removeLast();
        return 0;
    };
    api.text = [](MD_TEXTTYPE t, const char* s, unsigned n, void* p) {
        static_cast<Parser*>(p)->text(t, s, n);
        return 0;
    };
    const auto& bytes = parser.input.bytes;
    if (bytes.size() > std::numeric_limits<int>::max() ||
        md_parse(bytes.constData(), bytes.size(), &api, &parser) != 0)
        return {Block{source}};
    return std::move(parser.blocks);
}
}
