#pragma once

#include <cstddef>

// The sums that brains are made of. Tables are stored row after row.
//
// They exist twice: once for every processor, and once for newer ones that can do eight numbers at a
// time (AVX2), which is three to four times as fast. Get() picks at the start of the program.
namespace Pillar::BrainMath {

	struct Functions
	{
		// out = in * weights + biases, for several rows at once
		void (*Forward)(const float* in, size_t rows, size_t inputs, const float* weights, const float* biases, size_t outputs, float* out);
		// x / (1 + |x|): keeps every number between -1 and 1, and is much quicker than other curves.
		void (*Squash)(float* values, size_t count);
		// What each input had to do with the mistakes in the outputs: before = mistakes * weights, the other way round
		void (*Backward)(const float* mistakes, size_t rows, size_t inputs, const float* weights, size_t outputs, float* before);
		// Adds up which way each weight should go: weightSums += in, turned * mistakes
		void (*Gather)(const float* in, const float* mistakes, size_t rows, size_t inputs, size_t outputs, float* weightSums, float* biasSums);
		// One step of Adam. It remembers the direction (first) and the size (second) of the steps so far.
		void (*Step)(float* values, const float* sums, float* first, float* second, size_t count, float rate, float firstLeft, float secondLeft);
		const char* Name;
	};

	const Functions& Get();
	const Functions& GetForEveryProcessor();
	const Functions* GetAvx2(); // Null if this processor doesn't have it

}
