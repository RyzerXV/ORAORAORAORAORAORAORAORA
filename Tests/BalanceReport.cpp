// AI-vs-AI round robin. Prints a win-rate table so balance changes can be measured.
#include "TestUtil.h"
using namespace fc;

int main(int argc, char** argv)
{
	const Roster R = LoadRoster("Content/Data/Fighters");
	const int games = argc > 1 ? std::atoi(argv[1]) : 40;
	const AiLevel level = static_cast<AiLevel>(argc > 2 ? std::atoi(argv[2]) : 3);
	const MatchRules rules;
	const int n = 8;
	int win[8][8] = {}, played[8][8] = {}, timeouts = 0, rounds = 0;
	long frames = 0;
	for (int a = 0; a < n; ++a) for (int b = a + 1; b < n; ++b) for (int g = 0; g < games; ++g)
	{
		const bool swap = g & 1;
		MatchState s;
		StartMatch(R, rules, s, swap ? b : a, swap ? a : b, static_cast<uint32_t>(g * 7919 + a * 131 + b + 1));
		AiState ai[2]; ResetAi(ai[0], static_cast<uint32_t>(g * 13 + 1)); ResetAi(ai[1], static_cast<uint32_t>(g * 17 + 5));
		while (s.phase != Phase::MatchOver)
		{
			const InputBits p0 = ThinkAi(R, s, 0, level, ai[0]), p1 = ThinkAi(R, s, 1, level, ai[1]);
			Step(R, rules, s, p0, p1);
			if (s.phase == Phase::Fight) ++frames;
			for (int e = 0; e < s.numEvents; ++e) { timeouts += s.events[e].type == Ev::TimeUp; rounds += s.events[e].type == Ev::Fight; }
		}
		if (s.matchWinner == 2) continue;
		const int winner = (s.matchWinner == 0) != swap ? a : b, loser = winner == a ? b : a;
		++win[winner][loser]; ++played[a][b]; ++played[b][a];
	}
	std::printf("%-8s", "");
	for (int b = 0; b < n; ++b) std::printf("%8s", R.fighters[static_cast<size_t>(b)].id.c_str());
	std::printf("   total\n");
	for (int a = 0; a < n; ++a)
	{
		int w = 0, p = 0;
		std::printf("%-8s", R.fighters[static_cast<size_t>(a)].id.c_str());
		for (int b = 0; b < n; ++b)
		{
			if (a == b) { std::printf("%8s", "-"); continue; }
			std::printf("%7d%%", played[a][b] ? 100 * win[a][b] / played[a][b] : 0);
			w += win[a][b]; p += played[a][b];
		}
		std::printf("%7d%%\n", p ? 100 * w / p : 0);
	}
	std::printf("average round %.1f s, time-outs %d of %d rounds\n", static_cast<double>(frames) / 60.0 / rounds, timeouts, rounds);
	return 0;
}
