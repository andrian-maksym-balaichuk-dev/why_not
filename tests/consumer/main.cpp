#include <cstdint>
#include <string>
#include <whynot/report.hpp>
#include <whynot/tracker.hpp>

enum class reason : std::uint8_t
{
	closed,
	too_tall,
	count
};

int main()
{
	whynot::tracker<reason> t;
	t.reject(reason::too_tall);
	t.accept();
	const auto s = t.snapshot();
	const auto json = whynot::to_json(s, std::array<std::string_view, 2>{ "closed", "too_tall" });
	return ((s.evaluated() == 2) && (s[reason::too_tall] == 1) && (json.find("\"schema_version\":1") != std::string::npos)) ? 0 : 1;
}
