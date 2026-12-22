// Opt-in benchmark: reject() in a loop versus reject_many() over the same array of reasons.
// Usage: whynot_bulk_bench [--seed N] [--rounds N] [--csv FILE]
#include <whynot/buffered_tracker.hpp>
#include <whynot/tracker.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
#include <string>
#include <vector>

enum class reason3 : std::uint8_t
{
	a,
	b,
	c,
	count
};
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
enum class reason16 : std::uint8_t
{
	count = 16
};
enum class reason16Wide : std::uint16_t
{
	count = 8
};
enum class reason32Wide : std::uint32_t
{
	count = 4
};

namespace
{
	constexpr const char* kVariantNames[3] = { "reject_loop", "reject_many", "buffered_loop" };
	constexpr std::size_t ElementCount = 1'000'000;
	constexpr int Passes = 20;

	// Hides the pointer so repeated passes over the same data are not merged.
	template <class T>
	T* Escape(T* p)
	{
#if defined(__GNUC__) || defined(__clang__)
		asm volatile("" : "+r"(p) : : "memory");
#else
		static T* volatile sink;
		sink = p;
		p = sink;
#endif
		return p;
	}

	// uniform: independent random reasons. runs: 90% repeat the previous reason (long runs of one counter).
	template <class R>
	std::vector<R> MakeInput(const bool runs, const std::uint64_t seed)
	{
		std::mt19937_64 rng(seed);
		std::vector<R> out(ElementCount);
		auto current = static_cast<R>(0);
		for (auto& value : out)
		{
			if (!runs || (rng() % 10) == 0)
			{
				current = static_cast<R>(rng() % whynot::reason_count<R>);
			}
			value = current;
		}
		return out;
	}

	template <class R>
	double Loop(const std::vector<R>& input, whynot::snapshot<R>& out)
	{
		whynot::tracker<R> t;
		const auto start = std::chrono::steady_clock::now();
		for (int p = 0; p < Passes; ++p)
		{
			const auto* data = Escape(input.data());
			for (std::size_t i = 0; i < input.size(); ++i) { t.reject(data[i]); }
		}
		const auto stop = std::chrono::steady_clock::now();
		out = t.snapshot();
		return std::chrono::duration<double, std::nano>(stop - start).count();
	}

	template <class R>
	double LoopBuffered(const std::vector<R>& input, whynot::snapshot<R>& out)
	{
		whynot::buffered_tracker<R> t;
		const auto start = std::chrono::steady_clock::now();
		for (int p = 0; p < Passes; ++p)
		{
			const auto* data = Escape(input.data());
			for (std::size_t i = 0; i < input.size(); ++i) { t.reject(data[i]); }
		}
		const auto stop = std::chrono::steady_clock::now();
		out = t.snapshot();
		return std::chrono::duration<double, std::nano>(stop - start).count();
	}

	template <class R>
	double Many(const std::vector<R>& input, whynot::snapshot<R>& out)
	{
		whynot::tracker<R> t;
		const auto start = std::chrono::steady_clock::now();
		for (int p = 0; p < Passes; ++p) { t.reject_many(Escape(input.data()), input.size()); }
		const auto stop = std::chrono::steady_clock::now();
		out = t.snapshot();
		return std::chrono::duration<double, std::nano>(stop - start).count();
	}
	template <class R>
	bool RunEnum(const char* enumName, const std::uint64_t seed, const int rounds, std::mt19937_64& orderRng, std::ofstream& csv)
	{
		auto ok = true;
		for (const auto runs : { false, true })
		{
			const auto input = MakeInput<R>(runs, seed);
			const char* workload = runs ? "runs90" : "uniform";
			std::array<std::vector<double>, 3> samples;
			whynot::snapshot<R> a, b, c;
			Loop(input, a);
			Many(input, b);
			LoopBuffered(input, c); // warm-up
			for (int round = 0; round < rounds; ++round)
			{
				std::array<int, 3> order{ 0, 1, 2 };
				std::shuffle(order.begin(), order.end(), orderRng);
				for (const auto v : order)
				{
					const auto ns = (v == 0) ? Loop(input, a) : ((v == 1) ? Many(input, b) : LoopBuffered(input, c));
					const auto perElement = ns / (static_cast<double>(ElementCount) * Passes);
					samples[static_cast<std::size_t>(v)].push_back(perElement);
					csv << enumName << ',' << workload << ',' << round << ',' << kVariantNames[v] << ',' << perElement << '\n';
				}
				ok = ok && (a == b) && (a == c);
			}
			for (std::size_t v = 0; v < 3; ++v)
			{
				auto s = samples[v];
				std::sort(s.begin(), s.end());
				const auto q = [&](double f) {
					return s[static_cast<std::size_t>(f * static_cast<double>(s.size() - 1))];
				};
				std::printf("%-10s %-8s %-12s %9.3f %9.3f  ns/element\n", enumName, workload, kVariantNames[v], q(0.5), q(0.75) - q(0.25));
			}
		}
		return ok;
	}
}

int main(int argc, char** argv)
{
	auto seed = std::uint64_t{ std::random_device{}() } << 32 | std::random_device{}();
	auto rounds = 31;
	std::string csvPath = "whynot_bulk_bench.csv";
	for (int i = 1; i < argc; ++i)
	{
		const std::string arg = argv[i];
		if ((arg == "--seed") && (i + 1 < argc))
		{
			seed = std::strtoull(argv[++i], nullptr, 10);
		}
		else if ((arg == "--rounds") && (i + 1 < argc))
		{
			rounds = std::atoi(argv[++i]);
		}
		else if ((arg == "--csv") && (i + 1 < argc))
		{
			csvPath = argv[++i];
		}
	}
	std::ofstream csv(csvPath);
	csv << "enum,workload,round,variant,ns_per_element\n";
	std::mt19937_64 orderRng(seed ^ 0x5A5A5A5Au);
	std::printf(
	    "whynot_bulk_bench: seed=%llu elements=%zu passes=%d rounds=%d, enums of 1, 2 and 4 bytes\n",
	    static_cast<unsigned long long>(seed), ElementCount, Passes, rounds);
	std::printf("%-10s %-8s %-12s %9s %9s\n", "enum", "workload", "variant", "median", "IQR");
	auto ok = RunEnum<reason3>("u8 x 3", seed, rounds, orderRng, csv);
	ok = RunEnum<reason8>("u8 x 8", seed, rounds, orderRng, csv) && ok;
	ok = RunEnum<reason16>("u8 x 16", seed, rounds, orderRng, csv) && ok;
	ok = RunEnum<reason16Wide>("u16 x 8", seed, rounds, orderRng, csv) && ok;
	ok = RunEnum<reason32Wide>("u32 x 4", seed, rounds, orderRng, csv) && ok;
	std::printf("histograms %s\nraw samples: %s\n", ok ? "match" : "MISMATCH", csvPath.c_str());
	return ok ? 0 : 1;
}
