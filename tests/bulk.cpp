// reject_n, accept_n and reject_many must equal the same calls made one at a time.
#include <whynot/tracker.hpp>

#include "check.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>

enum class small : std::uint8_t
{
	a,
	b,
	c,
	count
};
enum class signedEnum : std::int8_t
{
	a,
	b,
	count
};
enum class eight : std::uint8_t
{
	a,
	b,
	c,
	d,
	e,
	f,
	g,
	h,
	count
}; // largest enum on the byte-counting path
enum class nine : std::uint8_t
{
	a,
	b,
	c,
	d,
	e,
	f,
	g,
	h,
	i,
	count
}; // smallest on the striped-histogram path
// SIMD boundaries: u8 up to 16 reasons, u16 up to 8, u32 up to 4 use explicit SIMD; one more reason uses histograms.
enum class u8x16 : std::uint8_t
{
	count = 16
};
enum class u8x17 : std::uint8_t
{
	count = 17
};
enum class u16x8 : std::uint16_t
{
	count = 8
};
enum class u16x9 : std::uint16_t
{
	count = 9
};
enum class i16x8 : std::int16_t
{
	count = 8
};
enum class u32x4 : std::uint32_t
{
	count = 4
};
enum class u32x5 : std::uint32_t
{
	count = 5
};
enum class i32x4 : std::int32_t
{
	count = 4
};
enum class i8x16 : std::int8_t
{
	count = 16
};
enum class u64x3 : std::uint64_t
{
	count = 3
};
enum class big : int
{
	count = 100
}; // above MaxStripedReasons: takes the plain-loop path

namespace
{
	template <class R>
	void CheckManyMatchesLoop(const std::vector<R>& reasons)
	{
		whynot::tracker<R> bulk;
		whynot::tracker<R> loop;
		bulk.reject_many(reasons.data(), reasons.size());
		for (const auto reason : reasons) { loop.reject(reason); }
		CHECK(bulk.snapshot() == loop.snapshot());
	}

	// Mixed valid and invalid values from a fixed pattern, lengths covering every remainder of the 4-way unroll.
	template <class R, class Underlying>
	std::vector<R> Pattern(const std::size_t length, const Underlying modulus)
	{
		std::vector<R> out;
		for (std::size_t i = 0; i < length; ++i)
		{
			out.push_back(static_cast<R>(static_cast<Underlying>((i * 7 + (i / 3)) % static_cast<std::size_t>(modulus))));
		}
		return out;
	}
}

namespace
{
	// Every fifth element is a negative or huge value of the enum's own type, so signed lanes must stay invalid.
	template <class R>
	std::vector<R> PatternWithExtremes(const std::size_t length)
	{
		using Underlying = std::underlying_type_t<R>;
		std::vector<R> out;
		for (std::size_t i = 0; i < length; ++i)
		{
			if ((i % 5) == 4)
			{
				if constexpr (std::is_signed_v<Underlying>)
				{
					out.push_back(static_cast<R>(static_cast<Underlying>(-1 - static_cast<int>(i % 3))));
				}
				else
				{
					out.push_back(static_cast<R>(std::numeric_limits<Underlying>::max() - static_cast<Underlying>(i % 3)));
				}
				continue;
			}
			out.push_back(static_cast<R>(static_cast<Underlying>(i % (whynot::reason_count<R> + 2))));
		}
		return out;
	}

	// Starting 0..15 elements into the buffer, so vector loads see every alignment.
	template <class R>
	void CheckAllOffsets(const std::vector<R>& reasons)
	{
		for (std::size_t offset = 0; (offset < 16) && (offset <= reasons.size()); ++offset)
		{
			whynot::tracker<R> bulk;
			whynot::tracker<R> loop;
			bulk.reject_many(reasons.data() + offset, reasons.size() - offset);
			for (std::size_t i = offset; i < reasons.size(); ++i) { loop.reject(reasons[i]); }
			CHECK(bulk.snapshot() == loop.snapshot());
		}
	}

	template <class R>
	void CheckExtremes()
	{
		for (const std::size_t length : { 0U, 1U, 15U, 16U, 17U, 31U, 254U, 255U, 256U, 4080U, 4081U, 5000U, 70000U })
		{
			const auto reasons = PatternWithExtremes<R>(length);
			CheckManyMatchesLoop(reasons);
			if (length <= 300)
			{
				CheckAllOffsets(reasons);
			}
		}
	}
}

int main()
{
	CheckExtremes<u8x16>();
	CheckExtremes<u8x17>();
	CheckExtremes<u16x8>();
	CheckExtremes<u16x9>();
	CheckExtremes<i16x8>();
	CheckExtremes<u32x4>();
	CheckExtremes<u32x5>();
	CheckExtremes<i32x4>();
	CheckExtremes<i8x16>();
	CheckExtremes<u64x3>();
	CheckExtremes<signedEnum>();

	// Short lengths cover every remainder of the 4-way unroll; the long ones cross the 255-element byte-chunk edges.
	std::vector<std::size_t> lengths;
	for (std::size_t length = 0; length <= 41; ++length) { lengths.push_back(length); }
	for (const std::size_t length : { 254U, 255U, 256U, 509U, 510U, 511U, 765U, 1000U, 4097U })
	{
		lengths.push_back(length);
	}
	for (const auto length : lengths)
	{
		CheckManyMatchesLoop(Pattern<eight, int>(length, 11));
		CheckManyMatchesLoop(Pattern<nine, int>(length, 12));
		CheckManyMatchesLoop(Pattern<small, int>(length, 6)); // values 0..5: 3, 4, 5 are invalid
		CheckManyMatchesLoop(Pattern<big, int>(length, 130));
	}
	{
		std::vector<signedEnum> reasons{ signedEnum::a,
			                             signedEnum::count,
			                             static_cast<signedEnum>(-1),
			                             static_cast<signedEnum>(-128),
			                             static_cast<signedEnum>(127),
			                             signedEnum::b };
		CheckManyMatchesLoop(reasons);
		whynot::tracker<signedEnum> t;
		t.reject_many(reasons.data(), reasons.size());
		CHECK(t.snapshot().invalid() == 4);
		CHECK(t.snapshot()[signedEnum::a] == 1);
		CHECK(t.snapshot()[signedEnum::b] == 1);
	}
	{ // empty input, null pointer with count zero, and accumulation onto existing counts
		whynot::tracker<small> t;
		t.reject(small::a);
		t.reject_many(nullptr, 0);
		const std::vector<small> none;
		t.reject_many(none.data(), none.size());
		CHECK(t.snapshot().evaluated() == 1);
		const std::vector<small> more{ small::a, small::c, small::count };
		t.reject_many(more.data(), more.size());
		CHECK(t.snapshot()[small::a] == 2 && t.snapshot()[small::c] == 1 && t.snapshot().invalid() == 1);
	}
	{ // reject_n and accept_n
		whynot::tracker<small> t;
		t.reject_n(small::b, 5);
		t.reject_n(small::b, 0);
		t.reject_n(small::count, 3);
		t.reject_n(static_cast<small>(200), 2);
		t.accept_n(7);
		t.accept_n(0);
		const auto s = t.snapshot();
		CHECK(s[small::b] == 5 && s[small::a] == 0 && s.invalid() == 5 && s.accepted() == 7 && s.evaluated() == 17);
	}
	{ // wraps modulo 2^64 like the per-call counters
		whynot::tracker<small> t;
		t.reject_n(small::a, std::numeric_limits<std::uint64_t>::max());
		t.reject_n(small::a, 1);
		CHECK(t.snapshot()[small::a] == 0);
	}
	{ // disabled mode: same API, nothing recorded
		whynot::tracker<small, false> t;
		const std::vector<small> reasons{ small::a, small::count };
		t.reject_many(reasons.data(), reasons.size());
		t.reject_n(small::a, 9);
		t.accept_n(9);
		CHECK(t.snapshot().evaluated() == 0);
	}
	static_assert(noexcept(whynot::tracker<small>{}.reject_many(nullptr, 0)));
	static_assert(noexcept(whynot::tracker<small>{}.reject_n(small::a, 1)));
	return check::finish("bulk");
}
