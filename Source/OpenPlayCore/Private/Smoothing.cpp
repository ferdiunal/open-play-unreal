#include "OpenPlayCore/Smoothing.h"

#include <algorithm>
#include <cmath>

namespace OpenPlay
{
	Smoothing::Smoothing(int ValueCount)
		: Alpha(2.0 / ((std::max)(1, ValueCount) + 1.0))
	{
	}

	void Smoothing::Add(double Value)
	{
		++Count;
		if (Count == 1)
		{
			Mean = Value;
			Variance = 0.0;
			return;
		}
		const double Delta = Value - Mean;
		Mean += Alpha * Delta;
		Variance = (1.0 - Alpha) * (Variance + Alpha * Delta * Delta);
	}

	double Smoothing::GetDeviation() const
	{
		return std::sqrt(Variance);
	}

	void Smoothing::Reset()
	{
		Mean = 0.0;
		Variance = 0.0;
		Count = 0;
	}
}
