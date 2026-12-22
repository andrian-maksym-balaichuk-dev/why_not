#include "check.hpp"
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <whynot/report.hpp>
#include <whynot/tracker.hpp>

using namespace std::string_view_literals;

enum class reason : std::uint8_t
{
	closed,
	too_tall,
	tiny,
	count
};

int main()
{
	whynot::tracker<reason> t;
	for (int i = 0; i < 3; ++i) { t.reject(reason::too_tall); }
	t.reject(reason::closed);
	t.reject(reason::tiny);
	t.accept();
	t.reject(static_cast<reason>(9));
	const auto s = t.snapshot();

	const std::string expected = "# TYPE whynot_rejected_total counter\n"
	                             "whynot_rejected_total{reason=\"closed\"} 1\n"
	                             "whynot_rejected_total{reason=\"too\\\"tall\"} 3\n"
	                             "whynot_rejected_total{reason=\"a\\\\b\\nc\"} 1\n"
	                             "# TYPE whynot_accepted_total counter\nwhynot_accepted_total 1\n"
	                             "# TYPE whynot_invalid_total counter\nwhynot_invalid_total 1\n";
	CHECK(whynot::to_prometheus(s, std::array<std::string_view, 3>{ "closed"sv, "too\"tall"sv, "a\\b\nc"sv }) == expected);

	const auto best = whynot::top(s, 2);
	CHECK(best.size() == 2);
	CHECK(best[0].first == reason::too_tall);
	CHECK(best[0].second == 3);
	CHECK(best[1].first == reason::closed); // tie with tiny keeps enum order
	CHECK(whynot::top(s, 10).size() == 3);
	CHECK(whynot::top(s, 0).empty());
	CHECK(whynot::top(whynot::tracker<reason>{}.snapshot(), 5).empty());
	CHECK(whynot::top(whynot::tracker<reason, false>{}.snapshot(), 5).empty());

	bool threw = false;
	try
	{
		(void)whynot::to_prometheus(s, std::array<std::string_view, 3>{ "\xff"sv, "b"sv, "c"sv });
	}
	catch (const std::invalid_argument&)
	{
		threw = true;
	}
	CHECK(threw);
	return check::finish("extras");
}
