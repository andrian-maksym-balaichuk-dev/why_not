#include <cstdint>
#include <string>
#include <whynot/report.hpp>
#include <whynot/tracker.hpp>

enum class reason : std::uint8_t
{
	x,
	y,
	count
};

std::string RunB()
{
	whynot::tracker<reason> t;
	t.reject(reason::y);
	t.reject(reason::y);
	return whynot::to_text(t.snapshot(), std::array<std::string_view, 2>{ "x", "y" });
}
