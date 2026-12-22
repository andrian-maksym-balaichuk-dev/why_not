// Ownership: a tracker has one owner. Stack tracker in the coordinator, explicit thread_local in workers.
// Workers reset before each job and publish a snapshot to their own slot; the coordinator merges after join.
#include <array>
#include <cstdint>
#include <functional>
#include <iostream>
#include <thread>
#include <whynot/tracker.hpp>

enum class reason : std::uint8_t
{
	odd,
	multiple_of_five,
	count
};

namespace
{
	thread_local whynot::tracker<reason> t_stats; // owned by exactly one thread

	void Worker(int first, int last, whynot::snapshot<reason>& slot)
	{
		t_stats.reset();
		for (auto i = first; i < last; ++i)
		{
			if ((i % 2) != 0)
			{
				t_stats.reject(reason::odd);
				continue;
			}
			if ((i % 5) == 0)
			{
				t_stats.reject(reason::multiple_of_five);
				continue;
			}
			t_stats.accept();
		}
		slot = t_stats.snapshot(); // publish a copy; never share the live tracker
	}
}

int main()
{
	std::array<whynot::snapshot<reason>, 2> slots;
	std::thread low(Worker, 0, 500, std::ref(slots[0]));
	std::thread high(Worker, 500, 1000, std::ref(slots[1]));
	low.join();
	high.join();

	whynot::tracker<reason> total; // stack ownership
	for (const auto& slot : slots) { total.merge(slot); }
	const auto s = total.snapshot();
	std::cout << "evaluated " << s.evaluated() << ", accepted " << s.accepted() << ", odd " << s[reason::odd]
	          << ", multiple_of_five " << s[reason::multiple_of_five] << '\n';
	return (s.evaluated() == 1000) ? 0 : 1;
}
