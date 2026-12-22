#pragma once
#include "../Source/IronClash/Core/FightAI.h"
#include "../Source/IronClash/Core/FightData.h"
#include "../Source/IronClash/Core/FightSim.h"
#include "../Source/IronClash/Core/RollbackSession.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

inline std::string ReadText(const std::string& path)
{
	std::ifstream in(path, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

inline fc::Roster LoadRoster(const std::string& dir)
{
	fc::Roster r;
	std::string error;
	const std::string base = ReadText(dir + "/base.ini");
	std::istringstream list(ReadText(dir + "/roster.ini"));
	for (std::string id; std::getline(list, id);)
	{
		if (!id.empty() && id.back() == '\r') id.pop_back();
		if (id.empty() || id[0] == ';') continue;
		fc::FighterDef d;
		if (!fc::ParseFighter(base, d, error)) { std::printf("base.ini: %s\n", error.c_str()); std::exit(1); }
		if (!fc::ParseFighter(ReadText(dir + "/" + id + ".ini"), d, error)) { std::printf("%s.ini: %s\n", id.c_str(), error.c_str()); std::exit(1); }
		if (!fc::FinalizeFighter(d, error)) { std::printf("%s\n", error.c_str()); std::exit(1); }
		r.fighters.push_back(d);
	}
	return r;
}
