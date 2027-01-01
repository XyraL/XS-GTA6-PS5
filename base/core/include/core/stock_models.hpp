#pragma once

#include "core/model_box.hpp"
#include "core/streamer.hpp"
#include "ol/types.hpp"

/* Saves the files of one of the game's own models, a part at a time, through the loader. */

namespace ol {

/* The handle of the game's own file, also while one of the user's is in its place. */
uint32_t stockHandleOf(uint32_t index);

namespace stockModels {

/* The name of one file of a model without its ending, such as banshee_mid, and what the game has to take it for. */
void writeName(List<char> out, ModelBox::Kind kind, const char *model, int32_t file);
streamer::FileKind fileKind(ModelBox::Kind kind, int32_t file);

[[nodiscard]] bool isBusy();

/* Puts the next part into the box. Returns whether the loader has something to save then. */
bool work();

/* `wrong` is nullptr when it was saved. */
void receive(const char *wrong);

void stop(const char *why);
void reset();

} // namespace stockModels

} // namespace ol
