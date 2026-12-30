#include "common/xml.hpp"

using namespace ol;

namespace {

bool isSpace(char letter) {
    return letter == ' ' || letter == '\t' || letter == '\r' || letter == '\n';
}

struct Escape {
    const char *code;
    char letter;
};

constexpr Escape escapes[] = {{"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}};

} // namespace

bool XmlReader::startsWith(const char *text) const {
    const size_t length = textLength(text);
    return left() >= length && sameBytes(at_, text, length);
}

bool XmlReader::skipPast(const char *text) {
    for (; at_ < end_; at_++) {
        if (startsWith(text)) {
            at_ += textLength(text);
            return true;
        }
    }
    return false;
}

void XmlReader::addText(const char *from, const char *to) {
    while (from < to && textLength_ == 0 && isSpace(*from)) {
        from++;
    }
    while (from < to && textLength_ < longestText - 1) {
        char letter = *from++;
        if (letter == '&') {
            for (const Escape &escape : escapes) {
                const size_t length = textLength(escape.code) - 1;
                if (static_cast<size_t>(to - from) >= length && sameBytes(from, escape.code + 1, length)) {
                    letter = escape.letter;
                    from += length;
                    break;
                }
            }
        }
        text_[textLength_++] = letter;
    }
    text_[textLength_] = '\0';
}

bool XmlReader::open(const char *name, size_t length) {
    if (depth_ == deepest || length == 0) {
        return false;
    }
    copyText(name_, sizeof name_, name, length);
    copyText(open_[depth_++], sizeof(Name), name, length);
    isStart_ = true;
    textLength_ = 0;
    text_[0] = '\0';
    return true;
}

bool XmlReader::close(const char *name, size_t length) {
    Name closed;
    copyText(closed, sizeof closed, name, length);
    if (depth_ == 0 || !sameText(open_[depth_ - 1], closed)) {
        return false;
    }
    copyText(name_, closed);
    depth_--;
    isStart_ = false;
    while (textLength_ > 0 && isSpace(text_[textLength_ - 1])) {
        text_[--textLength_] = '\0';
    }
    return true;
}

/* After the < of one. The values that it may have are skipped. */
bool XmlReader::readTag() {
    const bool isClosing = at_ < end_ && *at_ == '/';
    at_ += isClosing ? 1 : 0;
    const char *const name = at_;
    while (at_ < end_ && !isSpace(*at_) && *at_ != '>' && *at_ != '/') {
        at_++;
    }
    const auto length = static_cast<size_t>(at_ - name);
    char quote = '\0';
    char last = '\0';
    for (; at_ < end_ && (quote != '\0' || *at_ != '>'); at_++) {
        if (quote == '\0' && (*at_ == '"' || *at_ == '\'')) {
            quote = *at_;
        } else if (*at_ == quote) {
            quote = '\0';
        }
        last = *at_;
    }
    if (at_ == end_) {
        return false;
    }
    at_++;
    endsAtOnce_ = !isClosing && last == '/';
    return isClosing ? close(name, length) : open(name, length);
}

bool XmlReader::next() {
    if (endsAtOnce_) {
        endsAtOnce_ = false;
        return close(name_, textLength(name_));
    }
    if (!isStart_) {
        textLength_ = 0; /* it belonged to the one that ended */
        text_[0] = '\0';
    }
    while (at_ < end_) {
        if (*at_ != '<') {
            const char *const from = at_;
            while (at_ < end_ && *at_ != '<') {
                at_++;
            }
            addText(from, at_);
        } else if (startsWith("<!--")) {
            if (!skipPast("-->")) {
                return false;
            }
        } else if (startsWith("<?") || startsWith("<!")) {
            if (!skipPast(">")) {
                return false;
            }
        } else {
            at_++;
            return readTag();
        }
    }
    isWhole_ = depth_ == 0;
    return false;
}

const char *XmlReader::parent() const {
    const int32_t above = isStart_ ? depth_ - 2 : depth_ - 1;
    return above >= 0 ? open_[above] : "";
}

float XmlReader::number(float otherwise) const {
    float value = 0.0F;
    return parseFloat(text_, static_cast<size_t>(textLength_), value) ? value : otherwise;
}

bool XmlReader::isTrue() const {
    return sameText(text_, "true") || sameText(text_, "True") || sameText(text_, "1");
}

void appendXml(TextWriter &out, const char *text) {
    for (; *text != '\0'; text++) {
        const char *code = nullptr;
        for (const Escape &escape : escapes) {
            code = escape.letter == *text ? escape.code : code;
        }
        if (code != nullptr) {
            out.append(code);
        } else {
            out.append(*text);
        }
    }
}
