// Non-routing use: filter records with missing fields. Synthetic data.
#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <whynot/report.hpp>
#include <whynot/tracker.hpp>

enum class reason : std::uint8_t
{
	missing_name,
	missing_email,
	bad_age,
	count
};

namespace
{
	struct Record
	{
		std::optional<std::string> name;
		std::optional<std::string> email;
		int age;
	};

	constexpr int MaxAge = 120;
}

int main()
{
	const std::vector<Record> records{
		{ "Ada", "ada@example.test", 36 }, { std::nullopt, "x@example.test", 20 }, { "Bo", std::nullopt, 41 },
		{ "Cy", "cy@example.test", -1 },   { "Di", "di@example.test", 29 },        { std::nullopt, std::nullopt, 500 },
	};
	whynot::tracker<reason> stats;
	for (const auto& record : records)
	{
		if (!record.name)
		{
			stats.reject(reason::missing_name);
			continue;
		}
		if (!record.email)
		{
			stats.reject(reason::missing_email);
			continue;
		}
		if ((record.age < 0) || (record.age > MaxAge))
		{
			stats.reject(reason::bad_age);
			continue;
		}
		stats.accept();
	}
	std::cout << whynot::to_text(stats.snapshot(), std::array<std::string_view, 3>{ "missing_name", "missing_email", "bad_age" });
	return 0;
}
