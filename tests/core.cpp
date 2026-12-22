#include "check.hpp"
#include <cstdint>
#include <limits>
#include <whynot/tracker.hpp>

enum class r3 : std::uint8_t
{
	a,
	b,
	c,
	count
};
enum class one : int
{
	only,
	count
};
enum class sgn : std::int8_t
{
	a,
	b,
	count
};
enum class wide : std::uint64_t
{
	a,
	b,
	count
};
enum class unscoped_ok_check
{
	a,
	count
};
enum plain
{
	p0,
	count
};

using T = whynot::tracker<r3>;

// What C++20 can verify is verified; contiguity is documented, not checked.
static_assert(whynot::is_reason_enum_v<r3>);
static_assert(!whynot::is_reason_enum_v<int>);
static_assert(!whynot::is_reason_enum_v<plain>); // unscoped
enum class no_count
{
	a
};
enum class zero_count : int
{
	count
};
static_assert(!whynot::is_reason_enum_v<no_count>);
static_assert(!whynot::is_reason_enum_v<zero_count>);
static_assert(sizeof(T) == 5 * sizeof(std::uint64_t)); // (N + 2) * 8 bytes
static_assert(sizeof(whynot::tracker<one>) == 3 * sizeof(std::uint64_t));
static_assert(std::is_empty_v<whynot::tracker<r3, false>>);
static_assert(std::is_empty_v<whynot::snapshot<r3, false>>);
static_assert(
    noexcept(T{}.snapshot()) && noexcept(T{}.reset()) && noexcept(T{}.merge(T{}.snapshot())) &&
    noexcept(T{}.reject(static_cast<r3>(99))));

constexpr bool constexpr_ok()
{
	T t;
	t.accept();
	t.reject(r3::b);
	return t.snapshot().evaluated() == 2 && t.snapshot()[r3::b] == 1;
}
static_assert(constexpr_ok());

int main()
{
	{ // empty
		T t;
		const auto s = t.snapshot();
		CHECK(s.evaluated() == 0 && s.accepted() == 0 && s.rejected() == 0 && s.invalid() == 0);
		CHECK(s[r3::a] == 0 && s[r3::c] == 0);
	}
	{ // all accepted / all rejected
		T t;
		for (int i = 0; i < 1000; ++i) t.accept();
		auto s = t.snapshot();
		CHECK(s.accepted() == 1000 && s.rejected() == 0 && s.evaluated() == 1000);
		T u;
		for (int i = 0; i < 1000; ++i) u.reject(r3::c);
		s = u.snapshot();
		CHECK(s.accepted() == 0 && s.rejected() == 1000 && s[r3::c] == 1000 && s[r3::a] == 0);
	}
	{ // mixed + overlapping rules: same data, swapped check order, same accepted
		auto run = [](bool swap) {
			T t;
			for (int i = 0; i < 600; ++i)
			{
				const bool x = i % 2 == 0, y = i % 3 == 0; // overlap on i%6==0
				if (swap)
				{
					if (y)
					{
						t.reject(r3::b);
						continue;
					}
					if (x)
					{
						t.reject(r3::a);
						continue;
					}
				}
				else
				{
					if (x)
					{
						t.reject(r3::a);
						continue;
					}
					if (y)
					{
						t.reject(r3::b);
						continue;
					}
				}
				t.accept();
			}
			return t.snapshot();
		};
		const auto s1 = run(false), s2 = run(true);
		CHECK(s1.accepted() == s2.accepted() && s1.rejected() == s2.rejected());
		CHECK(s1[r3::a] == 300 && s1[r3::b] == 100);
		CHECK(s2[r3::b] == 200 && s2[r3::a] == 200);
		CHECK(s1.evaluated() == 600);
	}
	{ // invalid values: sentinel, beyond, negative, huge; never out of bounds
		T t;
		t.reject(r3::count);
		t.reject(static_cast<r3>(200));
		t.reject(static_cast<r3>(255));
		auto s = t.snapshot();
		CHECK(s.invalid() == 3 && s.rejected() == 3 && s.evaluated() == 3);
		CHECK(s[r3::a] == 0 && s[r3::b] == 0 && s[r3::c] == 0);
		CHECK(s[r3::count] == 0 && s[static_cast<r3>(255)] == 0);

		whynot::tracker<sgn> g;
		g.reject(sgn::count);
		g.reject(static_cast<sgn>(-1));
		g.reject(static_cast<sgn>(-128));
		g.reject(static_cast<sgn>(127));
		g.reject(sgn::b);
		auto gs = g.snapshot();
		CHECK(gs.invalid() == 4 && gs[sgn::b] == 1 && gs[sgn::a] == 0 && gs.rejected() == 5);
		CHECK(gs[static_cast<sgn>(-1)] == 0);

		whynot::tracker<one> o;
		o.reject(one::only);
		o.reject(one::count);
		o.reject(static_cast<one>(-1));
		o.reject(static_cast<one>(std::numeric_limits<int>::min()));
		o.reject(static_cast<one>(std::numeric_limits<int>::max()));
		CHECK(o.snapshot()[one::only] == 1 && o.snapshot().invalid() == 4);

		whynot::tracker<wide> w;
		w.reject(wide::a);
		w.reject(wide::count);
		w.reject(static_cast<wide>(std::numeric_limits<std::uint64_t>::max()));
		w.reject(static_cast<wide>(std::uint64_t{ 1 } << 32)); // would alias index 0 if narrowed
		CHECK(w.snapshot()[wide::a] == 1 && w.snapshot().invalid() == 3);
	}
	{ // snapshot independence, reset, repeated reset
		T t;
		t.accept();
		t.reject(r3::a);
		const auto s = t.snapshot();
		t.accept();
		t.reject(r3::a);
		CHECK(s.evaluated() == 2 && t.snapshot().evaluated() == 4);
		for (int k = 0; k < 5; ++k)
		{
			t.reset();
			CHECK(t.snapshot() == T{}.snapshot());
			for (int i = 0; i < 10 * (k + 1); ++i) t.accept();
			CHECK(t.snapshot().accepted() == static_cast<std::uint64_t>(10 * (k + 1)));
		}
		t.reset();
		t.reset();
		CHECK(t.snapshot().evaluated() == 0);
	}
	{ // merge equivalence; input untouched
		T a, b, both;
		for (int i = 0; i < 100; ++i)
		{
			auto& dst = i % 2 ? a : b;
			if (i % 5 == 0)
			{
				dst.accept();
				both.accept();
			}
			else if (i % 7 == 0)
			{
				dst.reject(r3::c);
				both.reject(r3::c);
			}
			else
			{
				dst.reject(static_cast<r3>(i % 4));
				both.reject(static_cast<r3>(i % 4));
			}
		}
		const auto sb = b.snapshot();
		T m;
		m.merge(a.snapshot());
		m.merge(sb);
		CHECK(m.snapshot() == both.snapshot());
		CHECK(b.snapshot() == sb);
		T self;
		self.accept();
		self.merge(self.snapshot());
		CHECK(self.snapshot().accepted() == 2);
	}
	{ // modulo 2^64 overflow, documented: doubling via self-merge reaches 2^64 == 0
		T t;
		t.accept();
		for (int i = 0; i < 63; ++i) { t.merge(t.snapshot()); }
		CHECK(t.snapshot().accepted() == (std::uint64_t{ 1 } << 63));
		t.merge(t.snapshot());
		CHECK(t.snapshot().accepted() == 0);
	}
	{ // disabled mode: same API, empty snapshots
		whynot::tracker<r3, false> d;
		d.accept();
		d.reject(r3::a);
		d.reject(r3::count);
		d.merge(d.snapshot());
		d.reset();
		const auto s = d.snapshot();
		CHECK(s.evaluated() == 0 && s.accepted() == 0 && s.rejected() == 0 && s.invalid() == 0 && s[r3::a] == 0);
	}
	return check::finish("core");
}
