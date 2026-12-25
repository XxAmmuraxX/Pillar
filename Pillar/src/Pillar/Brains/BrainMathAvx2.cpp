// Built for processors with AVX2. Nothing else may be in here, or it would crash on older ones.
#include "BrainMath.inl"

namespace Pillar::BrainMath {

	const Functions* MakeAvx2()
	{
		static const Functions functions{ Forward, Squash, Backward, Gather, Step, "AVX2" };
		return &functions;
	}

}
