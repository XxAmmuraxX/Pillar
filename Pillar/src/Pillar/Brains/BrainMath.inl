// The body of BrainMath.cpp and BrainMathAvx2.cpp, which are built with different settings.

#include "BrainMath.h"
#include <math.h>
#include <string.h>

#if defined(_MSC_VER)
#define PIL_RESTRICT __restrict
#else
#define PIL_RESTRICT __restrict__
#endif

namespace Pillar::BrainMath {

	// Nothing here may come from a header as an inline function. The linker keeps only one copy of those,
	// and it could be the one for newer processors.
	namespace {

		inline float Size(float value) { return value < 0.0f ? -value : value; }

		void Forward(const float* in, size_t rows, size_t inputs, const float* weights, const float* biases, size_t outputs, float* out)
		{
			for (size_t row = 0; row < rows; ++row)
			{
				const float* PIL_RESTRICT x = in + row * inputs;
				float* PIL_RESTRICT y = out + row * outputs;
				memcpy(y, biases, outputs * sizeof(float));
				size_t i = 0;
				for (; i + 4 <= inputs; i += 4) // Four at once, so that y is read and written less often
				{
					const float a = x[i], b = x[i + 1], c = x[i + 2], d = x[i + 3];
					const float* PIL_RESTRICT p = weights + i * outputs;
					const float* PIL_RESTRICT q = p + outputs;
					const float* PIL_RESTRICT r = q + outputs;
					const float* PIL_RESTRICT s = r + outputs;
					for (size_t j = 0; j < outputs; ++j)
						y[j] += a * p[j] + b * q[j] + c * r[j] + d * s[j];
				}
				for (; i < inputs; ++i)
				{
					const float a = x[i];
					const float* PIL_RESTRICT p = weights + i * outputs;
					for (size_t j = 0; j < outputs; ++j)
						y[j] += a * p[j];
				}
			}
		}

		void Squash(float* values, size_t count)
		{
			float* PIL_RESTRICT v = values;
			for (size_t i = 0; i < count; ++i)
				v[i] = v[i] / (1.0f + Size(v[i]));
		}

		void Backward(const float* mistakes, size_t rows, size_t inputs, const float* weights, size_t outputs, float* before)
		{
			for (size_t row = 0; row < rows; ++row)
			{
				const float* PIL_RESTRICT d = mistakes + row * outputs;
				float* PIL_RESTRICT b = before + row * inputs;
				for (size_t i = 0; i < inputs; ++i)
				{
					const float* PIL_RESTRICT w = weights + i * outputs;
					float sum = 0.0f;
					for (size_t j = 0; j < outputs; ++j)
						sum += w[j] * d[j];
					b[i] = sum;
				}
			}
		}

		void Gather(const float* in, const float* mistakes, size_t rows, size_t inputs, size_t outputs, float* weightSums, float* biasSums)
		{
			for (size_t row = 0; row < rows; ++row)
			{
				const float* PIL_RESTRICT d = mistakes + row * outputs;
				float* PIL_RESTRICT b = biasSums;
				for (size_t j = 0; j < outputs; ++j)
					b[j] += d[j];
			}
			for (size_t i = 0; i < inputs; ++i)
			{
				float* PIL_RESTRICT g = weightSums + i * outputs;
				size_t row = 0;
				for (; row + 4 <= rows; row += 4)
				{
					const float a = in[row * inputs + i], b = in[(row + 1) * inputs + i], c = in[(row + 2) * inputs + i], e = in[(row + 3) * inputs + i];
					const float* PIL_RESTRICT p = mistakes + row * outputs;
					const float* PIL_RESTRICT q = p + outputs;
					const float* PIL_RESTRICT r = q + outputs;
					const float* PIL_RESTRICT s = r + outputs;
					for (size_t j = 0; j < outputs; ++j)
						g[j] += a * p[j] + b * q[j] + c * r[j] + e * s[j];
				}
				for (; row < rows; ++row)
				{
					const float a = in[row * inputs + i];
					const float* PIL_RESTRICT p = mistakes + row * outputs;
					for (size_t j = 0; j < outputs; ++j)
						g[j] += a * p[j];
				}
			}
		}

		void Step(float* values, const float* sums, float* first, float* second, size_t count, float rate, float firstLeft, float secondLeft)
		{
			float* PIL_RESTRICT v = values;
			const float* PIL_RESTRICT g = sums;
			float* PIL_RESTRICT m = first;
			float* PIL_RESTRICT s = second;
			for (size_t i = 0; i < count; ++i)
			{
				m[i] = 0.9f * m[i] + 0.1f * g[i];
				s[i] = 0.999f * s[i] + 0.001f * g[i] * g[i];
				v[i] -= rate * (m[i] * firstLeft) / (sqrtf(s[i] * secondLeft) + 1e-8f);
			}
		}

	}

}
