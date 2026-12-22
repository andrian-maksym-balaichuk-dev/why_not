// One owner per tracker: each worker resets before every job, publishes a snapshot to its own slot
// before exiting, and the coordinator merges after join. No live tracker is read across threads.
#include "check.hpp"
#include <array>
#include <cstdint>
#include <thread>
#include <vector>
#include <whynot/tracker.hpp>

enum class reason : std::uint8_t
{
	a,
	b,
	count
};

namespace
{
	thread_local whynot::tracker<reason> t_tracker;

	// Deterministic job: n candidates, every 3rd rejected for a, every 5th (not 3rd) for b.
	void RunJob(int n)
	{
		t_tracker.reset();
		for (int i = 0; i < n; ++i)
		{
			if ((i % 3) == 0)
			{
				t_tracker.reject(reason::a);
			}
			else if ((i % 5) == 0)
			{
				t_tracker.reject(reason::b);
			}
			else
			{
				t_tracker.accept();
			}
		}
	}
}

int main()
{
	constexpr int Workers = 4;
	constexpr int BigJob = 30000;
	constexpr int SmallJob = 150;
	std::array<whynot::snapshot<reason>, Workers> slots{};
	std::array<whynot::snapshot<reason>, Workers> afterBig{};
	std::vector<std::thread> threads;
	for (int w = 0; w < Workers; ++w)
	{
		threads.emplace_back([&slots, &afterBig, w] {
			RunJob(BigJob);
			afterBig[static_cast<std::size_t>(w)] = t_tracker.snapshot();
			RunJob(SmallJob); // same thread, reused: must not carry BigJob counts
			slots[static_cast<std::size_t>(w)] = t_tracker.snapshot();
		});
	}
	for (auto& thread : threads) { thread.join(); }

	whynot::tracker<reason> total;
	for (const auto& slot : slots) { total.merge(slot); }
	const auto s = total.snapshot();
	CHECK(s.evaluated() == static_cast<std::uint64_t>(Workers) * SmallJob);
	CHECK(s[reason::a] == static_cast<std::uint64_t>(Workers) * 50);
	CHECK(s[reason::b] == static_cast<std::uint64_t>(Workers) * 20);
	CHECK(s.accepted() == static_cast<std::uint64_t>(Workers) * 80);
	for (const auto& snap : afterBig) { CHECK(snap.evaluated() == BigJob); }

	// The coordinator's own thread_local tracker is untouched by the workers.
	CHECK(t_tracker.snapshot().evaluated() == 0);
	return check::finish("workers");
}
