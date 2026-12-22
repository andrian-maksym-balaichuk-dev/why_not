// buffered_tracker must give exactly the counts a plain tracker gives, whatever the capacity and call order.
#include <whynot/buffered_tracker.hpp>

#include "check.hpp"

#include <cstdint>
#include <random>
#include <type_traits>
#include <vector>

enum class small : std::uint8_t
{
	a,
	b,
	c,
	count
};
enum class wide : std::int32_t
{
	count = 5
};

namespace
{
	// Random mix of accept, valid reasons and invalid values, applied identically to both trackers.
	template <class R, std::size_t Capacity>
	void CheckAgainstTracker(const std::size_t length, const std::uint64_t seed)
	{
		std::mt19937_64 rng(seed);
		whynot::tracker<R> plain;
		whynot::buffered_tracker<R, Capacity> buffered;
		for (std::size_t i = 0; i < length; ++i)
		{
			const auto pick = rng() % 12;
			if (pick == 0)
			{
				plain.accept();
				buffered.accept();
				continue;
			}
			const auto reason = static_cast<R>(static_cast<std::underlying_type_t<R>>(rng() % (whynot::reason_count<R> + 2)));
			plain.reject(reason);
			buffered.reject(reason);
		}
		CHECK(buffered.snapshot() == plain.snapshot());
		CHECK(buffered.snapshot() == plain.snapshot()); // a second snapshot with an empty buffer is unchanged
	}
}

int main()
{
	// Capacities around the flush boundary, lengths just below, at and above multiples of it.
	for (const std::size_t length : { 0U, 1U, 6U, 7U, 8U, 13U, 14U, 15U, 255U, 256U, 257U, 1000U })
	{
		CheckAgainstTracker<small, 1>(length, 1);
		CheckAgainstTracker<small, 7>(length, 2);
		CheckAgainstTracker<small, 256>(length, 3);
		CheckAgainstTracker<wide, 7>(length, 4);
		CheckAgainstTracker<wide, 256>(length, 5);
	}
	{ // reset discards buffered rejections
		whynot::buffered_tracker<small> t;
		t.reject(small::a);
		t.reject(small::b);
		t.reset();
		CHECK(t.snapshot().evaluated() == 0);
		t.reject(small::c);
		CHECK(t.snapshot()[small::c] == 1);
	}
	{ // snapshot is independent of later calls; merge, reject_n, accept_n and reject_many pass through
		whynot::buffered_tracker<small, 4> t;
		t.reject(small::a);
		const auto before = t.snapshot();
		t.reject(small::a);
		CHECK(before.evaluated() == 1);
		whynot::tracker<small> other;
		other.reject(small::b);
		t.merge(other.snapshot());
		t.reject_n(small::c, 3);
		t.accept_n(2);
		const small many[] = { small::a, small::count };
		t.reject_many(many, 2);
		const auto s = t.snapshot();
		CHECK(s[small::a] == 3 && s[small::b] == 1 && s[small::c] == 3 && s.accepted() == 2 && s.invalid() == 1);
	}
	static_assert(noexcept(whynot::buffered_tracker<small>{}.reject(small::a)));
	static_assert(sizeof(whynot::buffered_tracker<small, 256>) < 600);
	return check::finish("buffered");
}
