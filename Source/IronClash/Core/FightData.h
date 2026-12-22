// Parser for the text-based character files in Content/Data/Fighters.
#pragma once
#include "FightTypes.h"

namespace fc
{
// Applies one character file on top of `out` (load the shared base file first).
// Returns false and fills `error` ("line N: ...") on the first problem.
bool ParseFighter(const std::string& text, FighterDef& out, std::string& error);
// Resolves chain/parry ids to indices and sanity-checks frame data. Call once after the last ParseFighter.
bool FinalizeFighter(FighterDef& def, std::string& error);
// Human readable command ("Down, Forward + HP") for the move list.
std::string DescribeCommand(const MoveDef& move);
}
