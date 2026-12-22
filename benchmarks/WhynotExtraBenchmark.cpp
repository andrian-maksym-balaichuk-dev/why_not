// Extra measurements: memory footprint, other counting containers, threads and report cost.
// Plain std::chrono, median of interleaved rounds, runtime seed. Never pass/fail.
#include <whynot/buffered_tracker.hpp>
#include <whynot/report.hpp>
#include <whynot/tracker.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <map>
#include <random>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace
{
	enum class reason8 : std::uint8_t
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
	};

	constexpr std::size_t Elements = 1U << 20;
	constexpr int Rounds = 15;

	template <class T>
	inline void Escape(T*& pointer)
	{
		asm volatile("" : "+r"(pointer)::"memory");
	}

	double Seconds(const std::chrono::steady_clock::time_point a, const std::chrono::steady_clock::time_point b)
	{
		return std::chrono::duration<double>(b - a).count();
	}

	template <class F>
	double MedianNs(const F& run, const double divisor)
	{
		std::vector<double> samples;
		for (int r = 0; r < Rounds; ++r)
		{
			const auto start = std::chrono::steady_clock::now();
			run();
			samples.push_back(Seconds(start, std::chrono::steady_clock::now()) * 1e9 / divisor);
		}
		std::sort(samples.begin(), samples.end());
		return samples[samples.size() / 2];
	}

	std::uint64_t g_sink = 0;
} // namespace

int main()
{
	std::mt19937_64 rng(std::random_device{}());
	std::vector<reason8> input(Elements);
	for (auto& value : input) { value = static_cast<reason8>(rng() % 8); }
	const double n = static_cast<double>(Elements);

	std::printf("== Memory (bytes, sizeof)\n");
	std::printf("  tracker<8 reasons>            %zu\n", sizeof(whynot::tracker<reason8>));
	std::printf("  tracker<8 reasons, disabled>  %zu\n", sizeof(whynot::tracker<reason8, false>));
	std::printf("  buffered_tracker<8, 256>      %zu\n", sizeof(whynot::buffered_tracker<reason8>));
	std::printf("  std::array<uint64_t, 8>       %zu\n", sizeof(std::array<std::uint64_t, 8>));

	std::printf("\n== Single thread, ns per element (8 reasons, uniform, 1M elements, median of %d)\n", Rounds);
	const auto line = [&](const char* name, const double ns) { std::printf("  %-34s %.3f\n", name, ns); };
	line(
	    "tracker.reject loop",
	    MedianNs(
	        [&] {
		        whynot::tracker<reason8> t;
		        const reason8* d = input.data();
		        Escape(d);
		        for (std::size_t i = 0; i < Elements; ++i) { t.reject(d[i]); }
		        g_sink += t.snapshot().rejected();
	        },
	        n));
	line(
	    "tracker.reject_many",
	    MedianNs(
	        [&] {
		        whynot::tracker<reason8> t;
		        t.reject_many(input.data(), Elements);
		        g_sink += t.snapshot().rejected();
	        },
	        n));
	line(
	    "std::array<uint64_t>[i]++",
	    MedianNs(
	        [&] {
		        std::array<std::uint64_t, 8> a{};
		        const reason8* d = input.data();
		        Escape(d);
		        for (std::size_t i = 0; i < Elements; ++i) { ++a[static_cast<std::size_t>(d[i])]; }
		        g_sink += a[3];
	        },
	        n));
	line(
	    "std::unordered_map<int, uint64_t>",
	    MedianNs(
	        [&] {
		        std::unordered_map<int, std::uint64_t> m;
		        for (std::size_t i = 0; i < Elements; ++i) { ++m[static_cast<int>(input[i])]; }
		        g_sink += m[3];
	        },
	        n));
	line(
	    "std::map<int, uint64_t>",
	    MedianNs(
	        [&] {
		        std::map<int, std::uint64_t> m;
		        for (std::size_t i = 0; i < Elements; ++i) { ++m[static_cast<int>(input[i])]; }
		        g_sink += m[3];
	        },
	        n));

	std::printf("\n== Threads (ns per element, total elements split over the threads, median of %d)\n", Rounds);
	const unsigned threads = std::max(2U, std::min(8U, std::thread::hardware_concurrency()));
	std::printf("  threads: %u\n", threads);
	const auto parallel = [&](const auto& body) {
		std::vector<std::thread> pool;
		const std::size_t slice = Elements / threads;
		for (unsigned t = 0; t < threads; ++t)
		{
			pool.emplace_back([&, t] { body(t, input.data() + (t * slice), slice); });
		}
		for (auto& thread : pool) { thread.join(); }
	};
	line(
	    "shared atomic counters (relaxed)",
	    MedianNs(
	        [&] {
		        std::array<std::atomic<std::uint64_t>, 8> shared{};
		        parallel([&](unsigned, const reason8* d, std::size_t count) {
			        for (std::size_t i = 0; i < count; ++i)
			        {
				        shared[static_cast<std::size_t>(d[i])].fetch_add(1, std::memory_order_relaxed);
			        }
		        });
		        g_sink += shared[3].load();
	        },
	        n));
	line(
	    "tracker per thread + merge",
	    MedianNs(
	        [&] {
		        std::vector<whynot::tracker<reason8>> local(threads);
		        parallel([&](unsigned t, const reason8* d, std::size_t count) {
			        for (std::size_t i = 0; i < count; ++i) { local[t].reject(d[i]); }
		        });
		        whynot::tracker<reason8> total;
		        for (const auto& t : local) { total.merge(t.snapshot()); }
		        g_sink += total.snapshot().rejected();
	        },
	        n));
	line(
	    "tracker.reject_many per thread + merge",
	    MedianNs(
	        [&] {
		        std::vector<whynot::tracker<reason8>> local(threads);
		        parallel([&](unsigned t, const reason8* d, std::size_t count) { local[t].reject_many(d, count); });
		        whynot::tracker<reason8> total;
		        for (const auto& t : local) { total.merge(t.snapshot()); }
		        g_sink += total.snapshot().rejected();
	        },
	        n));

	std::printf("\n== Reporting (ns per call, after counting 1M elements)\n");
	whynot::tracker<reason8> counted;
	counted.reject_many(input.data(), Elements);
	const auto snap = counted.snapshot();
	constexpr std::array<std::string_view, 8> labels{ "a", "b", "c", "d", "e", "f", "g", "h" };
	line(
	    "snapshot()",
	    MedianNs(
	        [&] {
		        for (int i = 0; i < 1000; ++i) { g_sink += counted.snapshot().rejected(); }
	        },
	        1000));
	line(
	    "to_text",
	    MedianNs(
	        [&] {
		        for (int i = 0; i < 1000; ++i) { g_sink += whynot::to_text(snap, labels).size(); }
	        },
	        1000));
	line(
	    "to_json",
	    MedianNs(
	        [&] {
		        for (int i = 0; i < 1000; ++i) { g_sink += whynot::to_json(snap, labels).size(); }
	        },
	        1000));
	line(
	    "to_csv",
	    MedianNs(
	        [&] {
		        for (int i = 0; i < 1000; ++i) { g_sink += whynot::to_csv(snap, labels).size(); }
	        },
	        1000));
	line(
	    "to_prometheus",
	    MedianNs(
	        [&] {
		        for (int i = 0; i < 1000; ++i) { g_sink += whynot::to_prometheus(snap, labels).size(); }
	        },
	        1000));

	std::printf("\n(checksum %llu)\n", static_cast<unsigned long long>(g_sink));
	return 0;
}
