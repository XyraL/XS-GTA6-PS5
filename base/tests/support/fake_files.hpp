#pragma once

#include "core/file_box.hpp"
#include "game.hpp"

#include <cstring>
#include <map>
#include <string>

/* The folders on the console, and the loader that reads and writes the files in them. */
class FakeFiles {
  public:
    static std::map<std::string, std::string> &folder(ol::FileBox::Folder which) {
        static std::map<std::string, std::string> folders[ol::FileBox::folderCount];
        return folders[static_cast<uint32_t>(which)];
    }

    static std::map<std::string, std::string> &xml() { return folder(ol::FileBox::Folder::Xml); }
    static std::map<std::string, std::string> &mods() { return folder(ol::FileBox::Folder::Mods); }
    static std::map<std::string, std::string> &looks() { return folder(ol::FileBox::Folder::Looks); }

    static void clear() {
        xml().clear();
        mods().clear();
        looks().clear();
    }

    /* Answers the core, which sees it in the next frame. */
    static void answer() {
        ol::FileBox &box = ol::test::game.host.shared->files;
        if (box.asked == box.done) {
            return;
        }
        auto &files = folder(box.folder);
        box.answer = ol::FileBox::Answer::Done;
        if (box.act == ol::FileBox::Act::List) {
            auto *listed = reinterpret_cast<ol::FileBox::Listed *>(box.room);
            box.total = 0;
            for (const auto &[name, text] : files) {
                ol::FileBox::Listed &file = listed[box.total++];
                file = {};
                std::memcpy(file.name, name.data(), name.size());
                file.size = static_cast<uint32_t>(text.size());
            }
        } else if (box.act == ol::FileBox::Act::Write) {
            files[box.name] = std::string(reinterpret_cast<const char *>(box.room), box.size);
        } else if (!files.contains(box.name)) {
            box.answer = ol::FileBox::Answer::NotThere;
        } else {
            const std::string rest = files[box.name].substr(std::min<size_t>(box.start, files[box.name].size()));
            box.size = static_cast<uint32_t>(std::min<size_t>(rest.size(), ol::FileBox::roomSize));
            box.total = static_cast<uint32_t>(files[box.name].size());
            std::memcpy(box.room, rest.data(), box.size);
        }
        box.done = box.asked;
    }

    static void frames(int32_t count) {
        for (int32_t i = 0; i < count; i++) {
            ol::test::frame();
            answer();
        }
    }
};
