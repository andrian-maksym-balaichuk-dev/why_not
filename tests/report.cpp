#include "check.hpp"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <locale>
#include <string>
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
enum class lone : int
{
	only,
	count
};

// Detection idiom: true when both reports accept the label array (a wrong size is not viable).
template <class S, class A, class = void>
struct CanReport : std::false_type
{};

template <class S, class A>
struct CanReport<S, A, std::void_t<decltype(whynot::to_text(std::declval<const S&>(), std::declval<const A&>())), decltype(whynot::to_json(std::declval<const S&>(), std::declval<const A&>()))>>
: std::true_type
{};

int main(int argc, char** argv)
{
	whynot::tracker<reason> t;
	t.reject(reason::too_tall);
	for (int i = 0; i < 240000; ++i) { t.reject(reason::too_tall); }
	for (int i = 0; i < 130000; ++i) { t.reject(reason::closed); }
	for (int i = 0; i < 630000; ++i) { t.accept(); }
	t.reset();
	for (int i = 0; i < 240000; ++i) { t.reject(reason::too_tall); }
	for (int i = 0; i < 130000; ++i) { t.reject(reason::closed); }
	for (int i = 0; i < 630000; ++i) { t.accept(); }
	const auto s = t.snapshot();
	constexpr std::array<std::string_view, 2> labels{ "closed"sv, "too tall"sv };

	// Compile-time label count: a wrong size must not compile.
	static_assert(CanReport<decltype(s), std::array<std::string_view, 2>>::value);
	static_assert(!CanReport<decltype(s), std::array<std::string_view, 3>>::value);
	static_assert(!CanReport<decltype(s), std::array<std::string_view, 1>>::value);

	const auto text = whynot::to_text(s, labels);
	CHECK(text.find("evaluated: 1000000") == 0);
	CHECK(text.find("rejected:  370000") != std::string::npos);
	CHECK(text.find("closed: 130000 (35.1%)") != std::string::npos);
	CHECK(text.find("too tall: 240000 (64.9%)") != std::string::npos);
	CHECK(text.find("invalid:   0") != std::string::npos);

	// Empty denominator prints 0.0%, not nan.
	whynot::tracker<reason> empty;
	const auto emptyText = whynot::to_text(empty.snapshot(), labels);
	CHECK(emptyText.find("closed: 0 (0.0%)") != std::string::npos);
	CHECK(emptyText.find("nan") == std::string::npos);

	// Invalid shown separately, excluded from shares.
	whynot::tracker<reason> inv;
	inv.reject(reason::closed);
	inv.reject(reason::count);
	const auto invText = whynot::to_text(inv.snapshot(), labels);
	CHECK(invText.find("rejected:  2") != std::string::npos);
	CHECK(invText.find("invalid:   1") != std::string::npos);
	CHECK(invText.find("closed: 1 (100.0%)") != std::string::npos);

	// Disabled snapshots report zeros.
	whynot::tracker<reason, false> off;
	CHECK(whynot::to_text(off.snapshot(), labels).find("evaluated: 0") == 0);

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
	CHECK(whynot::to_json(s, labels).find("\"evaluated\":1000000,") != std::string::npos);
	CHECK(whynot::to_text(s, labels).find("evaluated: 1000000") == 0);
	std::locale::global(old);

	// Exact JSON, enum order, zero buckets kept.
	const std::string expectedEmptyJson =
	    R"({"schema_version":1,"evaluated":0,"accepted":0,"rejected":0,"invalid":0,"reasons":[{"index":0,"label":"closed","count":0},{"index":1,"label":"too tall","count":0}]})";
	CHECK(whynot::to_json(empty.snapshot(), labels) == expectedEmptyJson);

	// Escaping and duplicates: both reasons keep their own object.
	constexpr std::array<std::string_view, 2> nasty{ "q\"b\\n\n\t\x01\x1f/\xC3\xA9\xF0\x9F\x98\x80"sv,
		                                             "q\"b\\n\n\t\x01\x1f/\xC3\xA9\xF0\x9F\x98\x80"sv };
	const auto json = whynot::to_json(s, nasty);
	const std::string escapedLabel = R"("label":"q\"b\\n\n\t\u0001\u001f/)";
	CHECK(json.find(escapedLabel) != std::string::npos);
	CHECK(json.find("\"count\":130000") != std::string::npos && json.find("\"count\":240000") != std::string::npos);

	// Invalid UTF-8 is rejected: truncated, overlong, surrogate, > U+10FFFF, stray continuation.
	for (const auto bad : { "\xC3"sv, "\xC0\x80"sv, "\xED\xA0\x80"sv, "\xF4\x90\x80\x80"sv, "\x80"sv, "\xFF"sv, "\xE0\x80\x80"sv })
	{
		bool threw = false;
		try
		{
			(void)whynot::to_json(s, std::array<std::string_view, 2>{ bad, "x"sv });
		}
		catch (const std::invalid_argument&)
		{
			threw = true;
		}
		CHECK(threw);
		threw = false;
		try
		{
			(void)whynot::to_text(s, std::array<std::string_view, 2>{ "x"sv, bad });
		}
		catch (const std::invalid_argument&)
		{
			threw = true;
		}
		CHECK(threw);
	}

	// One-reason enum.
	whynot::tracker<lone> one;
	one.reject(lone::only);
	CHECK(whynot::to_text(one.snapshot(), std::array<std::string_view, 1>{ "only"sv }).find("only: 1 (100.0%)") != std::string::npos);

	if ((argc > 1) && (std::strcmp(argv[1], "--write-json") == 0) && (argc > 2))
	{
		std::ofstream out(argv[2], std::ios::binary);
		out << json << '\n' << whynot::to_json(s, labels) << '\n';
	}
	return check::finish("report");
}
