#pragma once

#include <cstdio>
#include <cstdlib>

namespace HelworksPS2
{
using Count = unsigned long long;

/// <summary>Reject malformed profiles before the VM starts.</summary>
[[noreturn]] inline void Invalid()
{
	std::fputs("HELWORKS_PS2_CLOCKS {\"phase\":\"invalid\"}\n", stderr);
	std::exit(EXIT_FAILURE);
}

/// <summary>Accept canonical integer percentages between 100 and 8000.</summary>
inline unsigned Percent(const char* value)
{
	if (!value)
		return 100;
	if (*value == '0')
		Invalid();
	unsigned result = 0;
	for (; *value; ++value)
	{
		if (*value < '0' || *value > '9')
			Invalid();
		result = result * 10 + (*value - '0');
		if (result > 8000)
			Invalid();
	}
	if (result < 100)
		Invalid();
	return result;
}

/// <summary>Accumulate one execution domain on the EE thread.</summary>
struct Costs
{
	Count samples = 0;
	Count base = 0;
	Count adjusted = 0;
};

inline Costs ee, gs;
inline unsigned remainder = 0;
inline const unsigned cpu = Percent(std::getenv("HELWORKS_PS2_CPU"));
inline const unsigned gpu = Percent(std::getenv("HELWORKS_PS2_GPU"));
inline const bool enabled = std::getenv("HELWORKS_PS2_CPU") || std::getenv("HELWORKS_PS2_GPU");

/// <summary>Emit both domains in one cumulative snapshot.</summary>
inline void Report(const char* phase)
{
	std::fprintf(stderr, "HELWORKS_PS2_CLOCKS {\"phase\":\"%s\",\"cpu\":%u,\"gpu\":%u,"
		"\"ee\":[%llu,%llu,%llu],\"gs\":[%llu,%llu,%llu]}\n",
		phase, cpu, gpu, ee.samples, ee.base, ee.adjusted, gs.samples, gs.base, gs.adjusted);
	std::fflush(stderr);
}

/// <summary>Publish sparse milestones while counting all positive inputs.</summary>
inline void Record(Costs& costs, const char* phase, unsigned base, unsigned adjusted)
{
	costs.base += base;
	costs.adjusted += adjusted;
	++costs.samples;
	if ((costs.samples & (costs.samples - 1)) == 0)
		Report(phase);
}

/// <summary>Keep fractional credit across interpreted blocks, including short loops.</summary>
inline unsigned ChargeEE(unsigned base)
{
	if (!enabled)
		return base;
	const Count numerator = base * 100ULL + remainder;
	const unsigned adjusted = static_cast<unsigned>(numerator / cpu);
	remainder = static_cast<unsigned>(numerator % cpu);
	Record(ee, "ee", base, adjusted);
	return adjusted;
}

/// <summary>Round transfer deadlines up before comparing against pending interrupts.</summary>
inline int Deadline(int base)
{
	if (!enabled || base <= 0)
		return base;
	return static_cast<int>((base * 100ULL + gpu - 1) / gpu);
}
}
