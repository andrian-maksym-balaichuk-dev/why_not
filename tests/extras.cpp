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

	// delta: interval counts, wrap-safe.
	whynot::tracker<reason> u;
	u.reject(reason::closed);
	const auto before = u.snapshot();
	u.reject(reason::closed);
	u.reject(reason::tiny);
	u.accept();
	u.reject(static_cast<reason>(9));
	const auto d = delta(u.snapshot(), before);
	CHECK(d[reason::closed] == 1);
	CHECK(d[reason::tiny] == 1);
	CHECK(d[reason::too_tall] == 0);
	CHECK(d.accepted() == 1);
	CHECK(d.invalid() == 1);
	CHECK(delta(before, before) == whynot::snapshot<reason>{});
	whynot::tracker<reason> wrapped;
	wrapped.reject_n(reason::closed, ~std::uint64_t{ 0 });
	const auto nearWrap = wrapped.snapshot();
	wrapped.reject_n(reason::closed, 3);
	CHECK(delta(wrapped.snapshot(), nearWrap)[reason::closed] == 3);
	CHECK(delta(whynot::tracker<reason, false>{}.snapshot(), whynot::tracker<reason, false>{}.snapshot()).evaluated() == 0);

	// reject_if: records only when failed and returns the flag.
	whynot::tracker<reason> r;
	CHECK(r.reject_if(true, reason::tiny));
	CHECK(!r.reject_if(false, reason::tiny));
	CHECK(r.snapshot()[reason::tiny] == 1);
	CHECK(r.snapshot().rejected() == 1);
	whynot::tracker<reason, false> off;
	CHECK(off.reject_if(true, reason::tiny));
	CHECK(!off.reject_if(false, reason::tiny));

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
