#include "about/about.hpp"

#include "ol_build.hpp"

using namespace ol;

namespace {

constexpr Item items[] = {
    Info(version::menuName, [](TextWriter &out) { out.append(version::menu); }),
    Info("Build ID", [](TextWriter &out) { out.append(version::build); }),
    Info("Base", [](TextWriter &out) { out.append(version::base); }),
    Info("Game", [](TextWriter &out) { out.append(gameVersion()); }),
    Info("License", [](TextWriter &out) { out.append("MIT"); }),
    Section("Credits"),
    Info("Menu by", [](TextWriter &out) { out.append("XyraLScripts"); }),
    Info("GitHub", [](TextWriter &out) { out.append("github.com/XyraL"); }),
    Info("Built on", [](TextWriter &out) { out.append("OpenLeonidaMenu"); }),
    Info("Original author", [](TextWriter &out) { out.append("James St-Pierre"); }),
    Info("Scripts run on", [](TextWriter &out) { out.append("Lua 5.4 by PUC-Rio"); }),
};

} // namespace

const Page aboutPage = {
    .title = "About",
    .items = items,
    .note = [](TextWriter &out) { out.append("v", version::menu); },
};
