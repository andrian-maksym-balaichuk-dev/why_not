#include "check.hpp"
#include <array>
#include <cstdint>
#include <locale>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <whynot/report.hpp>
#include <whynot/tracker.hpp>

using namespace std::string_view_literals;

enum class reason : std::uint8_t
{
	closed,
	too_tall,
	count
};

// Detection idiom: true when to_csv accepts the label array (a wrong size is not viable).
template <class S, class A, class = void>
struct CanCsv : std::false_type
{};

template <class S, class A>
struct CanCsv<S, A, std::void_t<decltype(whynot::to_csv(std::declval<const S&>(), std::declval<const A&>()))>> : std::true_type
{};

int main()
{
	whynot::tracker<reason> t;
	for (int i = 0; i < 240000; ++i) { t.reject(reason::too_tall); }
	for (int i = 0; i < 130000; ++i) { t.reject(reason::closed); }
	for (int i = 0; i < 630000; ++i) { t.accept(); }
	const auto s = t.snapshot();
	constexpr std::array<std::string_view, 2> labels{ "closed"sv, "too tall"sv };

	static_assert(CanCsv<decltype(s), std::array<std::string_view, 2>>::value);
	static_assert(!CanCsv<decltype(s), std::array<std::string_view, 3>>::value);
	static_assert(!CanCsv<decltype(s), std::array<std::string_view, 1>>::value);

	const std::string expected = "index,label,count\n0,closed,130000\n1,too tall,240000\n,evaluated,1000000\n"
	                             ",accepted,630000\n,rejected,370000\n,invalid,0\n";
	CHECK(whynot::to_csv(s, labels) == expected);

	whynot::tracker<reason> empty;
	const std::string expectedEmpty = "index,label,count\n0,closed,0\n1,too tall,0\n,evaluated,0\n"
	                                  ",accepted,0\n,rejected,0\n,invalid,0\n";
	CHECK(whynot::to_csv(empty.snapshot(), labels) == expectedEmpty);

	// Invalid reasons appear only in the totals.
	whynot::tracker<reason> inv;
	inv.reject(reason::count);
	const auto invCsv = whynot::to_csv(inv.snapshot(), labels);
	CHECK(invCsv.find("\n,rejected,1\n,invalid,1\n") != std::string::npos);
	CHECK(invCsv.find("0,closed,0\n1,too tall,0\n") != std::string::npos);

	whynot::tracker<reason, false> off;
	CHECK(whynot::to_csv(off.snapshot(), labels) == expectedEmpty);

	// Quoting: comma, quote, LF and CR; plain labels stay bare.
	const std::string quotedComma = "0,\"a,b\",130000\n";
	const std::string quotedQuote = "1,\"say \"\"hi\"\"\",240000\n";
	const auto commaQuote = whynot::to_csv(s, std::array<std::string_view, 2>{ "a,b"sv, "say \"hi\""sv });
	CHECK(commaQuote.find(quotedComma) != std::string::npos);
	CHECK(commaQuote.find(quotedQuote) != std::string::npos);
	const std::string quotedLf = "0,\"a\nb\",130000\n";
	const std::string quotedCr = "1,\"a\rb\",240000\n";
	const auto lineBreaks = whynot::to_csv(s, std::array<std::string_view, 2>{ "a\nb"sv, "a\rb"sv });
	CHECK(lineBreaks.find(quotedLf) != std::string::npos);
	CHECK(lineBreaks.find(quotedCr) != std::string::npos);
	const std::string bareUtf8 = "0,\xC3\xA9,130000\n";
	CHECK(whynot::to_csv(s, std::array<std::string_view, 2>{ "\xC3\xA9"sv, "x"sv }).find(bareUtf8) != std::string::npos);

	// Duplicate labels keep their own rows.
	const auto dup = whynot::to_csv(s, std::array<std::string_view, 2>{ "same"sv, "same"sv });
	const std::string dupRows = "0,same,130000\n1,same,240000\n";
	CHECK(dup.find(dupRows) != std::string::npos);

	// Invalid UTF-8 is rejected.
	for (const auto bad : { "\xC3"sv, "\xC0\x80"sv, "\xED\xA0\x80"sv, "\xF4\x90\x80\x80"sv, "\x80"sv, "\xFF"sv })
	{
		bool threw = false;
		try
		{
			(void)whynot::to_csv(s, std::array<std::string_view, 2>{ "x"sv, bad });
		}
		catch (const std::invalid_argument&)
		{
			threw = true;
		}
		CHECK(threw);
	}

	// A global locale with digit grouping must not leak into output.
	struct Grouping : std::numpunct<char>
	{
		char do_thousands_sep() const override
		{
			return ',';
		}
		std::string do_grouping() const override
		{
			return "\3";
		}
	};
	const auto old = std::locale::global(std::locale(std::locale::classic(), new Grouping));
	const auto grouped = whynot::to_csv(s, labels);
	std::locale::global(old);
	CHECK(grouped == expected);

	return check::finish("csv");
}
