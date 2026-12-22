// Same data as contract.cpp with the checks reversed: accepted is unchanged, but all
// 370,000 rejections move to the height bucket. A rejection histogram counts FIRST failures.
#include "check.hpp"
#include <cstdint>
#include <whynot/tracker.hpp>

enum class reason : std::uint8_t
{
	closed,
	too_tall,
	count
};

int main()
{
	whynot::tracker<reason> stats;
	for (int i = 0; i < 1'000'000; ++i)
	{
		const int bucket = i % 100;
		const bool closed = bucket < 13;
		const int limit_cm = bucket < 37 ? 380 : 450;
		if (400 > limit_cm)
		{
			stats.reject(reason::too_tall);
			continue;
		}
		if (closed)
		{
			stats.reject(reason::closed);
			continue;
		}
		stats.accept();
	}
	const auto s = stats.snapshot();
	CHECK(s.accepted() == 630'000);
	CHECK(s.rejected() == 370'000);
	CHECK(s[reason::closed] == 0);
	CHECK(s[reason::too_tall] == 370'000);
	return check::finish("contract_reversed");
}
