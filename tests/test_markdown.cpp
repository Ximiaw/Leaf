#include <QList>
#include <QString>
import mcpplibs.mtest;
import leaf.markdown;

using namespace mcpplibs::mtest;
using namespace leaf;

UTest blocks{"headings, quotes, lists and code", [] {
    auto b = parse("# 标题\n\n> 引用\n\n3. three\n   - [ ] task\n   - [x] done\n4. four\n\n---\n\n```cpp\n  int i = 0;\n```");
    expect(eq(int(b.size()), 8));
    if (b.size() != 8) return;
    expect(b[0].heading == 1 && b[0].text == "标题" && b[0].source == 2);
    expect(b[1].quote == 1 && b[1].text == "引用");
    expect(b[2].indent == 1 && b[2].marker == "3.");
    expect(b[3].indent == 2 && b[3].marker == "☐");
    expect(b[4].marker == "☑" && b[5].marker == "4.");
    expect(b[6].rule);
    expect(b[7].code && b[7].language == "cpp" && b[7].text == "  int i = 0;");
}};

UTest inline_markup{"inline runs and UTF-16 source positions", [] {
    const QString source = QString("𠀀汉").repeated(1024) + "\n\n前***中*** 后\\* &amp;\n尾  \n段";
    auto b = parse(source);
    expect(eq(int(b.size()), 2));
    if (b.size() != 2) return;
    const auto& p = b.last();
    expect(p.text == "前中 后* & 尾\n段");
    expect(p.source == source.indexOf(u'前'));
    expect(p.spans.size() == 1 && p.spans[0].flags == (Bold | Italic));
    int delta = p.source;
    for (int i = 0; i < p.text.size(); ++i) {
        for (auto [display, source] : p.offsets)
            if (display == i) delta = source - display;
        if (!p.text[i].isSpace()) expect(p.text[i] == source[i + delta]);
    }
}};

UTest entities{"named and numeric entities, URLs and image alt text", [] {
    auto b = parse("&copy; &#x5b57; &#131072; &NotEqualTilde; &#0; &bad;\n\n"
                   "[~~link~~](https://example.test/?a&amp;b) ![*图* &amp; 片](图.png)");
    expect(eq(int(b.size()), 2));
    if (b.size() != 2) return;
    expect(b[0].text == QString::fromUtf16(u"© 字 𠀀 ≂\u0338 \ufffd &bad;"));
    expect(b[1].text == QString::fromUtf16(u"link \ufffc"));
    const auto& spans = b[1].spans;
    expect(eq(int(spans.size()), 2));
    if (spans.size() != 2) return;
    expect(spans.first().flags == (Link | Strike) && spans.first().url == "https://example.test/?a&b");
    expect(spans.last().flags == Image && spans.last().src == "图.png" && spans.last().alt == "图 & 片");
    auto linked = parse("[![*示例*](图.png)](other.md#图)");
    expect(linked.size() == 1 && linked.first().spans.size() == 1);
    if (linked.isEmpty() || linked.first().spans.isEmpty()) return;
    const auto& image = linked.first().spans.first();
    expect(image.flags == (Link | Image) && image.src == "图.png" && image.alt == "示例");
    expect(image.url == "other.md#图");
}};

UTest html{"document HTML stays inert text", [] {
    auto b = parse("<script>foo()</script>\n\nA <img src='a'> B");
    expect(b.size() == 2 && b[0].text == "<script>foo()</script>" && b[1].spans.isEmpty());
}};

UTest table{"aligned tables retain empty cells", [] {
    auto b = parse("|a|b|c|\n|:--|:-:|--:|\n|A||`C`|\n");
    expect(eq(int(b.size()), 2));
    if (b.size() != 2) return;
    expect(b[0].header && b[0].columns == 3 && b[0].text == "a\tb\tc");
    expect(!b[1].header && b[1].align == QList<int>{-1, 0, 1} && b[1].text == "A\t\tC");
    expect(b[1].spans.size() == 1 && b[1].spans[0].flags == Mono && b[1].spans[0].start == 3);
}};

UTest notes{"footnotes link to definitions in reference order", [] {
    const QString text = "[^b]: 乙\n\n[^a]: 甲\n\n文[^a]末[^b]";
    auto b = parse(text);
    expect(eq(int(b.size()), 3));
    if (b.size() != 3) return;
    expect(b[0].text == "文[1]末[2]" && b[0].spans.first().url == "#fn1");
    expect(b[1].anchor == "fn1" && b[1].source == text.indexOf(u'甲'));
    expect(b[2].anchor == "fn2" && b[2].source == text.indexOf(u'乙'));
}};

UTest boundaries{"empty input, empty list items and multi-byte note labels", [] {
    expect(parse({}).isEmpty());
    auto items = parse("-\n- second\n");
    expect(items.size() == 2 && items[0].text.isEmpty() && items[1].text == "second");
    const QString s = "一个[^注]![图](leaf.png)\n\n[^注]: 注释";
    auto b = parse(s);
    expect(b.size() == 2 && b.first().text == QString::fromUtf16(u"一个[1]\ufffc"));
    if (b.size() == 2) {
        auto image = b.first().offsets.last();
        expect(image.first == 5 && image.second == s.indexOf("!["));
    }
}};
