#pragma once

#include "ol/ol.hpp"

/*
 * Goes through a text in XML, piece by piece:
 *
 *     for (XmlReader xml(text); xml.next();) {
 *         if (xml.isEnd("Model")) {
 *             use(xml.text());
 *         }
 *     }
 *
 * What an element has inside is known at its end. The file is somebody else's, so anything can be in it.
 */
class XmlReader {
  public:
    explicit XmlReader(ol::List<const char> text) : at_(text.begin()), end_(text.end()) {}

    /* Goes to the next start or end of an element. False at the end of the text, and when it is not XML. */
    bool next();

    /* Whether all of it was read, and every element ended. */
    [[nodiscard]] bool isWhole() const { return isWhole_; }

    [[nodiscard]] bool isStart(const char *name) const { return isStart_ && ol::sameText(name_, name); }
    [[nodiscard]] bool isEnd(const char *name) const { return !isStart_ && ol::sameText(name_, name); }

    /* Of the element that starts or ends here, and of the one around it. */
    [[nodiscard]] const char *name() const { return name_; }
    [[nodiscard]] const char *parent() const;
    [[nodiscard]] int32_t depth() const { return depth_; }

    /* At the end of an element: its text, without the spaces around it. Cut off when it is very long. */
    [[nodiscard]] const char *text() const { return text_; }

    /* The text as a value. The first is `otherwise` when it is not one. */
    [[nodiscard]] float number(float otherwise = 0.0F) const;
    [[nodiscard]] bool isTrue() const;

    static constexpr int32_t deepest = 16;
    static constexpr int32_t longestText = 2048;

  private:
    using Name = char[40];

    [[nodiscard]] size_t left() const { return static_cast<size_t>(end_ - at_); }
    [[nodiscard]] bool startsWith(const char *text) const;
    bool skipPast(const char *text);
    void addText(const char *from, const char *to);
    bool readTag();
    bool open(const char *name, size_t length);
    bool close(const char *name, size_t length);

    const char *at_;
    const char *end_;
    Name open_[deepest] = {};
    int32_t depth_ = 0;
    Name name_ = {};
    bool isStart_ = false;
    bool endsAtOnce_ = false; /* <like this/> */
    bool isWhole_ = false;
    char text_[longestText] = {};
    int32_t textLength_ = 0;
};

/* Adds a text with < and & written as XML wants them. */
void appendXml(ol::TextWriter &out, const char *text);
