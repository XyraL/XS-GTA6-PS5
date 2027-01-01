#pragma once

#include "ol/clothes.hpp"

/*
 * The picture on a piece of clothing. Every colour of a garment is a piece of its own, and each says which picture its
 * model shows. That can be changed for as long as the game runs; the save does not know about it. Whoever wears the
 * piece has to take it off and put it on again.
 */

namespace ol {

/* Shows the picture of another piece on this one. Returns false when one of them has none. */
bool takePrint(const ClothesPiece &piece, const ClothesPiece &from);

/* Shows the picture that is in the model itself, such as in one of the user's own. */
bool useModelsPrint(const ClothesPiece &piece);

/* Gives it its own picture back. */
bool resetPrint(const ClothesPiece &piece);

bool hasOtherPrint(const ClothesPiece &piece);

/* The hash of the name of its model, or 0. */
uint64_t modelOf(const ClothesPiece &piece);

inline constexpr auto printNeeds = listOf<Clothes::needs, addresses::outfitPieces, addresses::outfitPieceFind>;

} // namespace ol
