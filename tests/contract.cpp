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
	static_assert(noexcept(stats.accept()));
	static_assert(noexcept(stats.reject(reason::closed)));

	for (int i = 0; i < 1'000'000; ++i)
	{
		const int bucket = i % 100;
		const bool closed = bucket < 13;
		const int limit_cm = bucket < 37 ? 380 : 450;
		constexpr int truck_cm = 400;
		if (closed)
		{
			stats.reject(reason::closed);
			continue;
		}
		if (truck_cm > limit_cm)
		{
			stats.reject(reason::too_tall);
			continue;
		}
		stats.accept();
	}

	const auto s = stats.snapshot();
	return s.evaluated() == 1'000'000 && s.accepted() == 630'000 && s.rejected() == 370'000 &&
	        s[reason::closed] == 130'000 && s[reason::too_tall] == 240'000 && s.invalid() == 0 ?
	    0 :
	    1;
}
