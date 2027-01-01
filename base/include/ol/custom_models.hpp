#pragma once

#include "ol/types.hpp"

/*
 * Models that the user puts on the console as files, each in place of one of the game:
 *
 *     /data/<menu id>/cars/My Banshee/banshee.pft, banshee_mid.pft and banshee_hi.pft
 *     /data/<menu id>/clothes/My Shirt/<name of the piece>.pdr and <name of the piece>+hi.pdd
 *
 * Nothing is changed in the game until one of them is switched on. That takes a while, as the game first has to let go
 * of its own model. What was on is on again the next time, unless the game closed while it was new there. Only in
 * copies of the game that do not hide their code.
 */

namespace ol {

struct CustomModel {
    enum class Kind : uint8_t { Car, Clothes };
    enum class State : uint8_t {
        Off,
        Waiting, /* for the loader, or for the game to let go of its own model */
        On,
        Leaving, /* the same on the way back */
        Refused,
    };

    Kind kind = Kind::Car;
    State state = State::Off;
    const char *pack = "";  /* the folder it is in, or empty */
    const char *model = ""; /* the name of the game's model, or its hash as 0x and 16 digits */
    uint64_t hash = 0;      /* of that name */
    const char *text = "";  /* the state in words, or what is wrong */
};

/* Looks for files. The list changes some frames later, and so do the numbers of the models in it. */
void lookForCustomModels();

/* Counts the lists, so that a page notices a new one. 0 before the first. */
uint32_t customModelList();

/* The ones found the last time. */
int32_t customModelCount();
CustomModel customModel(int32_t number);

/* Only one for the same model of the game can be on. Returns false for files that can not be used. */
bool switchCustomModel(int32_t number, bool isOn);
void switchCustomModelsOff();

/* Compares the game with what is known about it, without changing anything. The result is also in the log. */
void checkForCustomModels();

/* What came out of it, or why nothing can be switched on. Empty before. */
const char *customModelsReport();

/* Saves the files of a model of the game into the export folder. For clothes, only the one for further away. */
void saveStockModel(CustomModel::Kind kind, const char *model);

/* How far that is. Empty before. */
const char *stockModelReport();
bool isSavingStockModel();

} // namespace ol
