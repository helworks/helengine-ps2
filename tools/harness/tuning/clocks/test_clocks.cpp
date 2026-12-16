#include "clocks.h"

#include <cassert>
#include <climits>

/// <summary>Check the active profile in a fresh process, including subcycle progress.</summary>
int main()
{
	namespace hw = HelworksPS2;
	for (unsigned percent = 100; percent <= 8000; ++percent)
	{
		char text[8];
		std::snprintf(text, sizeof(text), "%u", percent);
		assert(hw::Percent(text) == percent);
	}
	assert(hw::Percent(nullptr) == 100);
	assert(hw::Deadline(0) == 0);
	assert(hw::Deadline(-1) == -1);
	if (!hw::enabled)
	{
		assert(hw::ChargeEE(85) == 85);
		assert(hw::Deadline(85) == 85);
		assert(hw::ee.samples == 0);
		return 0;
	}

	hw::Report("config");
	hw::Count total = 0;
	for (unsigned i = 0; i < 8000; ++i)
	{
		total += hw::ChargeEE(1);
		assert(total == (i + 1) * 100ULL / hw::cpu);
	}
	assert(hw::ee.samples == 8000 && hw::ee.adjusted == total);
	total += hw::ChargeEE(UINT_MAX);
	assert(total == (8000ULL + UINT_MAX) * 100 / hw::cpu);

	for (int base = 1; base <= 8000; ++base)
	{
		const int adjusted = hw::Deadline(base);
		assert(adjusted > 0 && adjusted <= base);
		assert(adjusted * hw::gpu >= base * 100U);
		assert((adjusted - 1) * hw::gpu < base * 100U);
		hw::Record(hw::gs, "gs", base, adjusted);
	}
	assert(hw::gs.samples == 8000);
	assert(hw::Deadline(INT_MAX) == int((INT_MAX * 100ULL + hw::gpu - 1) / hw::gpu));
}
