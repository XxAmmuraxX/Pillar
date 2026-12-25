#include "WeightShift.h"

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace Pillar {

	static constexpr float Least = 0.02f; // Fewer feet than this don't hold anything.

	static float Smooth(float t) { t = glm::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

	// Whether the foot is ready to carry, from 0 to 1, and where it is then
	static float LookAhead(const WeightShift::Foot& foot, const glm::vec2& velocity, float time, glm::vec2& place)
	{
		// Weight comes and goes little by little, or the body would get a jerk with every step.
		const float takes = std::max(0.2f * foot.Air, 1e-3f), lands = foot.Lifts + foot.Air;
		place = foot.Place - velocity * time;
		if (time < foot.Lands)
			return 0.0f;
		if (time < foot.Lifts)
			return Smooth((foot.Lands > 0.0f ? time - foot.Lands : foot.Stood + time) / takes) * Smooth((foot.Lifts - time) / takes);
		if (time < lands)
			return 0.0f;
		place = foot.Next - velocity * (time - lands);
		return Smooth((time - lands) / takes);
	}

	// Shares the weight out so that it rests on one place, or as close to it as those feet allow. Each foot takes its part, and
	// the further it is on the side where more is needed, the more it takes on. That way none of them would ever have to pull.
	// How much more is a slope, and the right one is at the bottom of a valley. Gives back where the weight rests then.
	static glm::vec2 RestOn(const glm::vec2& wanted, float* loads, const glm::vec2* places, size_t count, float size)
	{
		// If the place is outside of the feet, the slope would get steeper for ever. So steepness costs a little.
		const float costs = 0.02f * size * size;
		struct Look
		{
			std::array<float, WeightShift::Most> Parts{};
			float Sum = 0.0f, Height = 0.0f, XX = 0.0f, XY = 0.0f, YY = 0.0f;
			glm::vec2 Mean{ 0.0f };
		};
		const auto look = [&](const glm::vec2& slope)
		{
			Look seen;
			for (size_t i = 0; i < count; ++i)
			{
				if (loads[i] <= 0.0f)
					continue;
				const glm::vec2 off = places[i] - wanted;
				const float part = seen.Parts[i] = loads[i] * std::exp(std::min(glm::dot(slope, off), 60.0f));
				seen.Sum += part;
				seen.Mean += part * off;
				seen.XX += part * off.x * off.x;
				seen.XY += part * off.x * off.y;
				seen.YY += part * off.y * off.y;
			}
			seen.Mean /= seen.Sum;
			seen.XX = seen.XX / seen.Sum - seen.Mean.x * seen.Mean.x + costs;
			seen.XY = seen.XY / seen.Sum - seen.Mean.x * seen.Mean.y;
			seen.YY = seen.YY / seen.Sum - seen.Mean.y * seen.Mean.y + costs;
			seen.Height = std::log(seen.Sum) + 0.5f * costs * glm::dot(slope, slope);
			return seen;
		};
		glm::vec2 slope(0.0f), step(0.0f);
		Look here = look(slope);
		bool isNew = true;
		for (int round = 0; round < 7; ++round)
		{
			if (isNew) // Newton's way down
			{
				const glm::vec2 off = here.Mean + slope * costs;
				step = glm::vec2(off.y * here.XY - off.x * here.YY, off.x * here.XY - off.y * here.XX) / (here.XX * here.YY - here.XY * here.XY);
				const float most = 6.0f / size, far = glm::length(step);
				if (far < 1e-4f / size)
					break;
				if (far > most)
					step *= most / far;
			}
			const Look there = look(slope + step);
			isNew = there.Height <= here.Height + 1e-6f;
			if (isNew)
			{
				slope += step;
				here = there;
			}
			else // Too far, and up on the other side
				step *= 0.35f;
		}
		for (size_t i = 0; i < count; ++i)
			loads[i] = here.Parts[i] / here.Sum;
		return wanted + here.Mean;
	}

	WeightShift::Result WeightShift::WorkOut(Foot* feet, size_t count, const Walk& walk)
	{
		count = std::min(count, Most);
		Result result;
		result.PerSecond = std::sqrt(std::max(walk.Gravity, 0.1f) / std::max(walk.Height, 0.01f));
		const float falls = result.PerSecond, cycle = std::max(walk.Cycle, 0.05f), size = std::max(walk.Size, 1e-3f);

		// Where the feet press now, on average, and which of them do. Then the same for the whole round of steps that comes
		// next. After that it begins again.
		struct Moment
		{
			std::array<float, Most> Loads;
			std::array<glm::vec2, Most> Places;
			glm::vec2 Presses{ 0.0f };
			float Carried = 0.0f;
		};
		float shares = 0.0f;
		for (size_t i = 0; i < count; ++i)
			shares += feet[i].Share;
		const auto look = [&](Moment& moment, float time)
		{
			for (size_t i = 0; i < count; ++i)
			{
				moment.Loads[i] = feet[i].Share * LookAhead(feet[i], walk.Velocity, time, moment.Places[i]);
				moment.Presses += moment.Loads[i] * moment.Places[i];
				moment.Carried += moment.Loads[i];
			}
			moment.Carried = shares > 0.0f ? moment.Carried / shares : 0.0f;
			if (moment.Carried > Least)
				moment.Presses /= moment.Carried * shares;
			return moment.Carried > Least;
		};
		Moment now;
		const bool isHeld = look(now, 0.0f);
		result.Carried = now.Carried;
		for (size_t i = 0; i < count; ++i)
		{
			result.Lacking += (feet[i].Share - now.Loads[i]) * now.Places[i] / std::max(shares, 1e-6f);
			feet[i].Load = 0.0f;
		}
		if (!isHeld) // It jumps, or falls.
			return result;

		constexpr size_t Moments = 24;
		std::array<Moment, Moments> moments;
		std::array<bool, Moments> isKnown{};
		glm::vec2 middle(0.0f);
		float known = 0.0f;
		for (size_t m = 0; m < Moments; ++m)
			if ((isKnown[m] = look(moments[m], (m + 0.5f) / Moments * cycle)))
			{
				middle += moments[m].Presses;
				++known;
			}
		if (known == 0.0f)
			return result;
		middle /= known;
		if (!walk.IsGoing && isKnown[Moments - 1]) // It will stand on all of them.
			middle = moments[Moments - 1].Presses;

		// How far it would sway like this, and how much its speed would change. A creature chooses for itself which feet carry
		// more. So it doesn't stop at every step just because its heaviest foot is in front, but goes on nearly evenly.
		const float pace = glm::length(walk.Velocity);
		const glm::vec2 along = pace > 1e-4f ? walk.Velocity / pace : glm::vec2(0.0f, -1.0f), across(-along.y, along.x);
		float sways = 0.0f, hurries = 0.0f; // Squares
		for (int wave = 1; walk.IsGoing && wave <= 3; ++wave)
		{
			const float turns = glm::two_pi<float>() * wave, perSecond = turns / cycle;
			glm::vec2 cosine(0.0f), sine(0.0f);
			for (size_t m = 0; m < Moments; ++m)
				if (isKnown[m])
				{
					const float angle = turns * (m + 0.5f) / Moments;
					cosine += (moments[m].Presses - middle) * std::cos(angle);
					sine += (moments[m].Presses - middle) * std::sin(angle);
				}
			// A body is slow: it hardly follows what happens quickly.
			const float follows = 2.0f / Moments / (1.0f + perSecond * perSecond / (falls * falls));
			const auto square = [&](const glm::vec2& way) { const float c = glm::dot(cosine, way) * follows, s = glm::dot(sine, way) * follows; return c * c + s * s; };
			sways += square(across);
			hurries += square(along) * perSecond * perSecond;
		}
		const float mostSway = 0.035f * size, mostHurry = 0.17f * pace;
		const float shareAcross = walk.Amount * std::min(1.0f, mostSway / std::max(std::sqrt(sways), 1e-6f));
		const float shareAlong = walk.Amount * (walk.IsGoing ? std::min(1.0f, mostHurry / std::max(std::sqrt(hurries), 1e-6f)) : 1.0f);
		const auto wanted = [&](const Moment& moment) { const glm::vec2 off = moment.Presses - middle; return along * (glm::dot(off, along) * shareAlong) + across * (glm::dot(off, across) * shareAcross); };

		RestOn(wanted(now), now.Loads.data(), now.Places.data(), count, size);
		for (size_t i = 0; i < count; ++i)
			feet[i].Load = now.Loads[i];

		// What happens soon counts more than what happens later: whoever leans has only a moment to do something about it.
		float before = 1.0f;
		for (size_t m = 0; m < Moments; ++m)
		{
			const float after = std::exp(-falls * cycle * (m + 1.0f) / Moments);
			if (isKnown[m])
				result.Goal += RestOn(wanted(moments[m]), moments[m].Loads.data(), moments[m].Places.data(), count, size) * (before - after);
			before = after;
		}
		result.Goal /= 1.0f - before;
		const float farthest = 0.12f * size * std::max(walk.Amount, 1.0f), far = glm::length(result.Goal);
		if (far > farthest)
			result.Goal *= farthest / far;
		return result;
	}

} // namespace Pillar
