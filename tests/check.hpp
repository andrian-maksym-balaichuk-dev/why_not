// Tiny check macro that stays active in Release (unlike assert).
#pragma once
#include <cstdio>

namespace check
{
	inline int& total()
	{
		static int n = 0;
		return n;
	}
	inline int& failed()
	{
		static int n = 0;
		return n;
	}
	inline int finish(const char* name)
	{
		std::printf("%s: %d checks, %d failed\n", name, total(), failed());
		return failed() ? 1 : 0;
	}
} // namespace check

#define CHECK(c)                                                                                                       \
	do                                                                                                                 \
	{                                                                                                                  \
		++::check::total();                                                                                            \
		if (!(c))                                                                                                      \
		{                                                                                                              \
			std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                 \
			++::check::failed();                                                                                       \
		}                                                                                                              \
	} while (0)
