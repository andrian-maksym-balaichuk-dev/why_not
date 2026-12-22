// Opt-in benchmark: the same filter with four sinks. Timing is informational, never pass/fail.
// Usage: whynot_bench [--seed N] [--rounds N] [--csv FILE] [--smoke]
#include <whynot/tracker.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <numeric>
#include <random>
#include <string>
#include <vector>

#ifdef __APPLE__
#include <sys/sysctl.h>
#endif

#ifndef WHYNOT_BENCH_FLAGS
#define WHYNOT_BENCH_FLAGS "unknown"
#endif

enum class reason : std::uint8_t
{
	closed,
	too_tall,
	too_wide,
	count
};

namespace
{
// Keeps each Filter instantiation a separate function so its assembly can be inspected.
#if defined(_MSC_VER)
#define NoInline __declspec(noinline)
#else
#define NoInline [[gnu::noinline]]
#endif

	struct Candidate
	{
		std::uint32_t id;
		std::uint16_t heightLimitCm;
		std::uint16_t widthLimitCm;
		bool closed;
	};

	constexpr std::uint16_t TruckHeightCm = 400;
	constexpr std::uint16_t TruckWidthCm = 250;
	constexpr std::size_t CandidateCount = 1'000'000;

	// Hides a pointer from the optimizer so repeated passes over the same data are not merged.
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

	// Multiset of candidates from fixed modular patterns: 13% closed, 37% height limit 380 (else 450),
	// 10% width limit 240 (else 300). Shuffled by the recorded seed before any timing.
	std::vector<Candidate> MakeInput(std::uint64_t seed, std::size_t count)
	{
		std::vector<Candidate> input(count);
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto b = i % 100;
			input[i] = { static_cast<std::uint32_t>(i), static_cast<std::uint16_t>((b < 37) ? 380 : 450),
				         static_cast<std::uint16_t>(((i / 100) % 10 == 0) ? 240 : 300), b < 13 };
		}
		std::mt19937_64 rng(seed);
		std::shuffle(input.begin(), input.end(), rng);
		return input;
	}

	struct NoSink
	{
		void accept() {}
		void reject(reason) {}
	};
	struct ManualSink
	{
		std::array<std::uint64_t, 3> counts{};
		std::uint64_t accepted = 0;
		void accept()
		{
			++accepted;
		}
		void reject(reason r)
		{
			++counts[static_cast<std::size_t>(r)];
		}
	};
	struct TrackerSink
	{
		whynot::tracker<reason> t;
		void accept()
		{
			t.accept();
		}
		void reject(reason r)
		{
			t.reject(r);
		}
	};
	struct DisabledSink
	{
		whynot::tracker<reason, false> t;
		void accept()
		{
			t.accept();
		}
		void reject(reason r)
		{
			t.reject(r);
		}
	};

	// The filter. Returns a checksum over accepted candidates so the result stays observable.
	template <class Sink>
	NoInline std::uint64_t Filter(const Candidate* data, std::size_t count, Sink& sink)
	{
		std::uint64_t checksum = 0;
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto& c = data[i];
			if (c.closed)
			{
				sink.reject(reason::closed);
				continue;
			}
			if (TruckHeightCm > c.heightLimitCm)
			{
				sink.reject(reason::too_tall);
				continue;
			}
			if (TruckWidthCm > c.widthLimitCm)
			{
				sink.reject(reason::too_wide);
				continue;
			}
			sink.accept();
			checksum += c.id * 2654435761u;
		}
		return checksum;
	}

	struct Result
	{
		std::uint64_t checksum = 0;
		std::array<std::uint64_t, 4> hist{}; // accepted, closed, too_tall, too_wide
	};

	constexpr const char* Names[4] = { "filter_only", "disabled", "manual", "whynot" };

	// One timed batch of `reps` passes. Histograms are consumed after the clock stops.
	template <class Sink, class Extract>
	double RunBatch(const std::vector<Candidate>& input, std::uint64_t reps, Result& out, Extract extract)
	{
		Sink sink;
		std::uint64_t checksum = 0;
		const auto start = std::chrono::steady_clock::now();
		for (std::uint64_t r = 0; r < reps; ++r) { checksum += Filter(Escape(input.data()), input.size(), sink); }
		const auto stop = std::chrono::steady_clock::now();
		out.checksum = checksum;
		extract(sink, out);
		return std::chrono::duration<double, std::nano>(stop - start).count();
	}

	double Run(int variant, const std::vector<Candidate>& input, std::uint64_t reps, Result& out)
	{
		switch (variant)
		{
		case 0: return RunBatch<NoSink>(input, reps, out, [](NoSink&, Result&) {});
		case 1: return RunBatch<DisabledSink>(input, reps, out, [](DisabledSink&, Result&) {});
		case 2:
			return RunBatch<ManualSink>(input, reps, out, [](ManualSink& s, Result& o) {
				o.hist = { s.accepted, s.counts[0], s.counts[1], s.counts[2] };
			});
		default:
			return RunBatch<TrackerSink>(input, reps, out, [](TrackerSink& s, Result& o) {
				const auto snap = s.t.snapshot();
				o.hist = { snap.accepted(), snap[reason::closed], snap[reason::too_tall], snap[reason::too_wide] };
			});
		}
	}

	std::string Cpu()
	{
#ifdef __APPLE__
		char buf[256]{};
		std::size_t n = sizeof buf;
		if (sysctlbyname("machdep.cpu.brand_string", buf, &n, nullptr, 0) == 0)
		{
			return buf;
		}
#elif defined(__linux__)
		std::ifstream f("/proc/cpuinfo");
		for (std::string line; std::getline(f, line);)
		{
			if (line.rfind("model name", 0) == 0)
			{
				return line.substr(line.find(':') + 2);
			}
		}
#elif defined(_WIN32)
		if (const char* p = std::getenv("PROCESSOR_IDENTIFIER"))
		{
			return p;
		}
#endif
		return "unknown";
	}

	const char* Os()
	{
#if defined(__APPLE__)
		return "macOS";
#elif defined(__linux__)
		return "Linux";
#elif defined(_WIN32)
		return "Windows";
#else
		return "unknown";
#endif
	}

	const char* Compiler()
	{
#if defined(__clang__)
		return "clang " __clang_version__;
#elif defined(__GNUC__)
		return "gcc " __VERSION__;
#elif defined(_MSC_VER)
		return "msvc";
#else
		return "unknown";
#endif
	}
}

int main(int argc, char** argv)
{
	auto seed = std::uint64_t{ std::random_device{}() } << 32 | std::random_device{}();
	auto rounds = 31;
	auto smoke = false;
	std::string csvPath = "whynot_bench.csv";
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
		else if (arg == "--smoke")
		{
			smoke = true;
		}
	}
	const std::size_t count = smoke ? 20'000 : CandidateCount;
	const auto reps = std::uint64_t{ smoke ? 2u : 20u }; // ~20M candidates per batch: far above clock resolution
	if (smoke)
	{
		rounds = 3;
	}
	if (!smoke && (rounds < 21))
	{
		std::fprintf(stderr, "need at least 21 rounds\n");
		return 2;
	}

	const auto input = MakeInput(seed, count);

	// Reference result from an untimed pass; every variant must reproduce it.
	ManualSink ref;
	const auto refChecksum = Filter(input.data(), input.size(), ref) * reps;
	const std::array<std::uint64_t, 4> refHist = { ref.accepted * reps, ref.counts[0] * reps, ref.counts[1] * reps,
		                                           ref.counts[2] * reps };

	// Warm-up: one full batch per variant, not recorded.
	for (int v = 0; v < 4; ++v)
	{
		Result r;
		Run(v, input, reps, r);
	}

	std::vector<std::vector<double>> samples(4);
	std::ofstream csv(csvPath);
	csv << "round,position,variant,total_ns,candidates,ns_per_candidate\n";
	std::mt19937_64 orderRng(seed ^ 0xA5A5A5A5u);
	auto ok = true;
	for (int round = 0; round < rounds; ++round)
	{
		std::array<int, 4> order{ 0, 1, 2, 3 };
		std::shuffle(order.begin(), order.end(), orderRng); // varying order, interleaved variants
		for (int pos = 0; pos < 4; ++pos)
		{
			const auto v = order[static_cast<std::size_t>(pos)];
			Result r;
			const auto ns = Run(v, input, reps, r);
			const auto candidates = static_cast<double>(count) * static_cast<double>(reps);
			samples[static_cast<std::size_t>(v)].push_back(ns / candidates);
			csv << round << ',' << pos << ',' << Names[v] << ',' << static_cast<std::uint64_t>(ns) << ','
			    << static_cast<std::uint64_t>(candidates) << ',' << ns / candidates << '\n';
			ok = ok && (r.checksum == refChecksum);
			if (v >= 2)
			{
				ok = ok && (r.hist == refHist);
			}
		}
	}

	std::printf(
	    "whynot_bench: seed=%llu candidates=%zu passes/batch=%llu rounds=%d samples/variant=%d\n",
	    static_cast<unsigned long long>(seed), count, static_cast<unsigned long long>(reps), rounds, rounds);
	std::printf("compiler: %s\nflags: %s\ncpu: %s\nos: %s\n", Compiler(), WHYNOT_BENCH_FLAGS, Cpu().c_str(), Os());
	std::printf(
	    "input: shuffled; 13%% closed, 37%% height limit 380cm (else 450), 10%% width limit 240cm (else 300); "
	    "truck 400x250cm\n");
	std::printf("checksums and histograms %s\n", ok ? "match across variants" : "MISMATCH");
	std::printf("%-12s %10s %10s %10s %10s\n", "variant", "median", "min", "max", "IQR");
	for (std::size_t v = 0; v < 4; ++v)
	{
		auto s = samples[v];
		std::sort(s.begin(), s.end());
		const auto q = [&](double f) { return s[static_cast<std::size_t>(f * static_cast<double>(s.size() - 1))]; };
		std::printf("%-12s %10.3f %10.3f %10.3f %10.3f  ns/candidate\n", Names[v], q(0.5), s.front(), s.back(), q(0.75) - q(0.25));
	}
	std::printf("raw samples: %s\n", csvPath.c_str());
	return ok ? 0 : 1;
}
