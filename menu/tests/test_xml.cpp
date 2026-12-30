#include "check.hpp"

#include "common/xml.hpp"

#include <string>

using namespace ol;

namespace {

/* What the reader makes of a text: +name for a start, -name=text for an end. */
std::string readAll(const std::string &text, bool isWhole = true) {
    std::string all;
    XmlReader xml({text.data(), static_cast<int32_t>(text.size())});
    while (xml.next()) {
        all += xml.isStart(xml.name()) ? "+" : "-";
        all += xml.name();
        if (xml.isEnd(xml.name()) && *xml.text() != '\0') {
            all += std::string("=") + xml.text();
        }
        all += ' ';
    }
    CHECK_EQUAL(xml.isWhole(), isWhole);
    return all;
}

} // namespace

TEST(readsElementsAndTheirText) {
    CHECK_EQUAL(readAll("<a><b> one two </b><c/></a>"), "+a +b -b=one two +c -c -a ");
    CHECK_EQUAL(readAll("<?xml version=\"1.0\"?>\r\n<!-- <x> -->\n<a b=\"1>2\" c='/'>\n  5 &lt; 6 &amp; 7\n</a>\n"),
                "+a -a=5 < 6 & 7 ");
    CHECK_EQUAL(readAll("<a>1<b/>2</a>"), "+a +b -b -a=2 ");
    CHECK_EQUAL(readAll(""), "");
    CHECK_EQUAL(readAll("no xml at all"), "");
}

TEST(knowsWhatIsAroundAnElement) {
    const std::string text = "<map><place><x>1.5</x></place><x>-2</x><on>true</on></map>";
    XmlReader xml({text.data(), static_cast<int32_t>(text.size())});
    CHECK(xml.next() && xml.isStart("map"));
    CHECK_EQUAL(std::string(xml.parent()), "");
    CHECK(xml.next() && xml.isStart("place"));
    CHECK_EQUAL(std::string(xml.parent()), "map");
    CHECK(xml.next() && xml.isStart("x"));
    CHECK_EQUAL(std::string(xml.parent()), "place");
    CHECK(xml.next() && xml.isEnd("x"));
    CHECK_EQUAL(std::string(xml.parent()), "place");
    CHECK_EQUAL(xml.number(), 1.5F);
    CHECK(xml.next() && xml.isEnd("place"));
    CHECK(xml.next() && xml.next() && xml.isEnd("x"));
    CHECK_EQUAL(std::string(xml.parent()), "map");
    CHECK_EQUAL(xml.number(), -2.0F);
    CHECK(xml.next() && xml.next() && xml.isTrue());
    CHECK_EQUAL(xml.number(7.0F), 7.0F);
}

/* Files come from anywhere, and some are cut off. */
TEST(stopsAtBrokenFiles) {
    CHECK_EQUAL(readAll("<a><b>1</a>", false), "+a +b ");
    CHECK_EQUAL(readAll("<a><b>1</b>", false), "+a +b -b=1 ");
    CHECK_EQUAL(readAll("<a><b", false), "+a ");
    CHECK_EQUAL(readAll("</a>", false), "");
    CHECK_EQUAL(readAll("<a><!-- ", false), "+a ");
    CHECK_EQUAL(readAll("<>", false), "");
    std::string deep;
    for (int i = 0; i < 100; i++) {
        deep += "<a>";
    }
    readAll(deep, false);
    readAll("<" + std::string(5000, 'n') + ">" + std::string(50000, 't') + "</" + std::string(5000, 'n') + ">");
}

TEST(writesWhatItCanRead) {
    char text[80];
    TextWriter out(text);
    out.append("<a>");
    appendXml(out, "Tom & \"Jerry\" <3");
    out.append("</a>");
    CHECK_EQUAL(std::string(text), "<a>Tom &amp; &quot;Jerry&quot; &lt;3</a>");
    CHECK_EQUAL(readAll(text), "+a -a=Tom & \"Jerry\" <3 ");
}
