#pragma once

#include "OpenPlayCore/Export.h"

namespace OpenPlay
{
	/**
	 * An exponential moving average with its standard deviation. Covers about the last `ValueCount` values without
	 * keeping them. Adapted from Mirror's `ExponentialMovingAverage` (MIT, see THIRD-PARTY-NOTICES.md).
	 */
	class OPENPLAYCORE_API Smoothing
	{
	public:
		explicit Smoothing(int ValueCount);

		/** Adds one value. The first one is the average. */
		void Add(double Value);
		/** The average so far, 0 before the first value. */
		double GetMean() const { return Mean; }
		/** How far the values usually are from the average. */
		double GetDeviation() const;
		/** How many values were added since the last reset. */
		int GetCount() const { return Count; }
		/** Forgets everything. */
		void Reset();

	private:
		double Alpha = 1.0;
		double Mean = 0.0;
		double Variance = 0.0;
		int Count = 0;
	};
}
