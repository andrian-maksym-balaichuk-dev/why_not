// Counts calls to the replaceable global allocation functions (all threads) and requires zero
// during tracking. Limits: it sees only operator new/new[] (plain, nothrow, aligned); malloc,
// mmap, placement new and custom allocators bypass it. Not built under sanitizers.
#include "check.hpp"
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <vector>
#include <whynot/tracker.hpp>

namespace
{
	std::atomic<std::uint64_t> g_calls{ 0 };

	void Release(void* p) noexcept
	{
#ifdef _MSC_VER
		_aligned_free(p);
#else
		std::free(p);
#endif
	}

	void* Allocate(std::size_t size, std::size_t align)
	{
		g_calls.fetch_add(1, std::memory_order_relaxed);
		if (size == 0)
		{
			size = 1;
		}
		if (align < alignof(std::max_align_t))
		{
			align = alignof(std::max_align_t);
		}
		const auto rounded = (size + align - 1) / align * align; // aligned_alloc needs a multiple
#ifdef _MSC_VER
		void* p = _aligned_malloc(rounded, align);
#else
		void* p = std::aligned_alloc(align, rounded);
#endif
		if (p == nullptr)
		{
			throw std::bad_alloc{};
		}
		return p;
	}
}

void* operator new(std::size_t n)
{
	return Allocate(n, 0);
}
void* operator new[](std::size_t n)
{
	return Allocate(n, 0);
}
void* operator new(std::size_t n, std::align_val_t a)
{
	return Allocate(n, static_cast<std::size_t>(a));
}
void* operator new[](std::size_t n, std::align_val_t a)
{
	return Allocate(n, static_cast<std::size_t>(a));
}
void* operator new(std::size_t n, const std::nothrow_t&) noexcept
{
	try
	{
		return Allocate(n, 0);
	}
	catch (...)
	{
		return nullptr;
	}
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept
{
	try
	{
		return Allocate(n, 0);
	}
	catch (...)
	{
		return nullptr;
	}
}
void operator delete(void* p) noexcept
{
	Release(p);
}
void operator delete[](void* p) noexcept
{
	Release(p);
}
void operator delete(void* p, std::size_t) noexcept
{
	Release(p);
}
void operator delete[](void* p, std::size_t) noexcept
{
	Release(p);
}
void operator delete(void* p, std::align_val_t) noexcept
{
	Release(p);
}
void operator delete[](void* p, std::align_val_t) noexcept
{
	Release(p);
}
void operator delete(void* p, std::size_t, std::align_val_t) noexcept
{
	Release(p);
}
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept
{
	Release(p);
}

enum class reason : std::uint8_t
{
	a,
	b,
	c,
	count
};

namespace
{
	struct alignas(64) Wide
	{
		char c;
	};

	void* volatile g_sink = nullptr; // keeps the compiler from eliding new/delete pairs
}

int main(int argc, char**)
{
	// Positive control: the detector must see each form before its silence means anything.
	{
		const auto before = g_calls.load();
		auto* p = new int(1);
		auto* q = new int[4];
		auto* w = new Wide;
		auto* x = new (std::nothrow) int(2);
		std::vector<int> v(100);
		g_sink = p;
		g_sink = q;
		g_sink = w;
		g_sink = x;
		g_sink = v.data();
		CHECK(g_calls.load() - before == 5);
		delete p;
		delete[] q;
		delete w;
		delete x;
	}

	// Warm up the harness (stdio, locale, check machinery) outside the measurement.
	whynot::tracker<reason> t;
	t.accept();
	CHECK(t.snapshot().evaluated() == 1);
	t.reset();
	std::printf("warm\n");

	// Runtime-varying inputs, including invalid values; argc keeps the seed opaque to the compiler.
	std::uint64_t x = 0x9E3779B97F4A7C15ull + static_cast<std::uint64_t>(argc);
	const auto before = g_calls.load();
	for (int i = 0; i < 5'000'000; ++i)
	{
		x ^= x << 13;
		x ^= x >> 7;
		x ^= x << 17;
		const auto v = static_cast<unsigned>(x % 11);
		if (v < 5)
		{
			t.accept();
		}
		else
		{
			t.reject(static_cast<reason>(v - 5));
		} // v-5 in 0..5: 3,4,5 are invalid
		if ((i % 1'000'000) == 999'999)
		{
			t.merge(t.snapshot());
		}
	}
	const auto during = g_calls.load() - before;
	const auto s = t.snapshot(); // consume every counter after measuring
	const auto sum = s.accepted() + s[reason::a] + s[reason::b] + s[reason::c] + s.invalid();
	CHECK(during == 0);
	CHECK(sum == s.evaluated());
	CHECK(s.evaluated() > 5'000'000);
	CHECK(s.invalid() > 0);
	return check::finish("alloc");
}
