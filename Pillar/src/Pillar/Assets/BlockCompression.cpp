#include "Pillar/Assets/BlockCompression.h"
#include "Pillar/Assets/ParallelFor.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>

// How these formats store pixels is described in the Khronos Data Format Specification, chapters
// "RGTC" (BC4 and BC5) and "BPTC" (BC7).

namespace Pillar {

    namespace {

        constexpr int PixelCount = 16;

        // By channel, then by pixel. From 0 to 255.
        struct Block
        {
            float Values[4][PixelCount];
        };

        // Fills the bytes from the lowest bit up.
        class BitWriter
        {
        public:
            explicit BitWriter(uint8_t* bytes) : m_Bytes(bytes) {}

            void Write(uint32_t value, int bits)
            {
                for (int i = 0; i < bits; ++i, ++m_Position)
                    m_Bytes[m_Position / 8] |= (value >> i & 1) << m_Position % 8;
            }

        private:
            uint8_t* m_Bytes;
            int m_Position = 0;
        };

        // The pair of ends whose blends come closest to the values, given how far each value lies
        // from the first end (0) to the second (1). A negative position leaves the value out.
        // Returns false if the positions don't tell the ends apart.
        bool FitEnds(const float* values, const float* positions, float& first, float& second)
        {
            float aa = 0, ab = 0, bb = 0, av = 0, bv = 0;
            for (int i = 0; i < PixelCount; ++i)
            {
                if (positions[i] < 0)
                    continue;
                const float b = positions[i], a = 1 - b;
                aa += a * a;
                ab += a * b;
                bb += b * b;
                av += a * values[i];
                bv += b * values[i];
            }
            const float determinant = aa * bb - ab * ab;
            if (determinant < 0.001f)
                return false;
            first = std::clamp((av * bb - bv * ab) / determinant, 0.0f, 255.0f);
            second = std::clamp((bv * aa - av * ab) / determinant, 0.0f, 255.0f);
            return true;
        }

        // --- BC4 -----------------------------------------------------------------------------

        // One channel: two ends of 8 bits, then 3 bits per pixel that pick one of 8 values. If the
        // first end is larger, the other 6 values lie between the ends. If not, 4 do, and the last
        // two are 0 and 255.
        struct ChannelFit
        {
            int Ends[2] = {};
            uint8_t Picks[PixelCount] = {};
            float Error = FLT_MAX;
        };

        void TryEnds(const float* values, int first, int second, ChannelFit& best)
        {
            const int steps = first > second ? 7 : 5;
            float palette[8] = { float(first), float(second), 0, 0, 0, 0, 0, 255 };
            for (int i = 1; i < steps; ++i)
                palette[i + 1] = float(first * (steps - i) + second * i) / steps;

            ChannelFit fit;
            fit.Ends[0] = first;
            fit.Ends[1] = second;
            fit.Error = 0;
            for (int i = 0; i < PixelCount; ++i)
            {
                float smallest = FLT_MAX;
                for (int k = 0; k < 8; ++k)
                {
                    const float distance = std::fabs(palette[k] - values[i]);
                    if (distance < smallest)
                    {
                        smallest = distance;
                        fit.Picks[i] = static_cast<uint8_t>(k);
                    }
                }
                fit.Error += smallest * smallest;
            }
            if (fit.Error < best.Error)
                best = fit;
        }

        void PackChannel(const float* values, uint8_t* out)
        {
            const auto [low, high] = std::minmax_element(values, values + PixelCount);
            ChannelFit best;
            TryEnds(values, int(*high), int(*low), best);

            // The ends that fit these picks best are close to the best ends of all.
            float positions[PixelCount], first, second;
            for (int i = 0; i < PixelCount; ++i)
                positions[i] = best.Picks[i] < 2 ? float(best.Picks[i]) : float(best.Picks[i] - 1) / 7;
            if (best.Error > 0 && FitEnds(values, positions, first, second))
                TryEnds(values, int(first + 0.5f), int(second + 0.5f), best);
            for (float before = FLT_MAX; best.Error > 0 && best.Error < before;)
            {
                before = best.Error;
                const int ends[2] = { best.Ends[0], best.Ends[1] };
                for (int move = 0; move < 9; ++move)
                    if (move != 4)
                        TryEnds(values, std::clamp(ends[0] + move / 3 - 1, 0, 255), std::clamp(ends[1] + move % 3 - 1, 0, 255), best);
            }

            BitWriter bits(out);
            bits.Write(best.Ends[0], 8);
            bits.Write(best.Ends[1], 8);
            for (const uint8_t pick : best.Picks)
                bits.Write(pick, 3);
        }

        // --- BC7 -----------------------------------------------------------------------------

        // Each pixel is a blend of two end colours. How far it lies between them, in 64ths:
        constexpr int Blends2[4] = { 0, 21, 43, 64 };
        constexpr int Blends3[8] = { 0, 9, 18, 27, 37, 46, 55, 64 };
        constexpr int Blends4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

        int Blend(int first, int second, int blend) { return ((64 - blend) * first + blend * second + 32) >> 6; }

        // To 8 bits, by repeating the highest bits at the end.
        int Expand(int value, int bits) { return value << (8 - bits) | value >> (2 * bits - 8); }

        struct ColorFit
        {
            int Ends[2][4] = {}; // As stored, with the lowest bit that the channels share.
            uint8_t Picks[PixelCount] = {};
            float Error = FLT_MAX;
        };

        // The line through the pixels along which they differ most.
        void FindLine(const Block& block, uint32_t pixels, float ends[2][4])
        {
            float mean[4] = {}, count = 0;
            for (int i = 0; i < PixelCount; ++i)
            {
                if (!(pixels >> i & 1))
                    continue;
                ++count;
                for (int c = 0; c < 4; ++c)
                    mean[c] += block.Values[c][i];
            }
            float spread[4][4] = {};
            for (float& value : mean)
                value /= count;
            for (int i = 0; i < PixelCount; ++i)
            {
                if (!(pixels >> i & 1))
                    continue;
                float d[4];
                for (int c = 0; c < 4; ++c)
                    d[c] = block.Values[c][i] - mean[c];
                for (int a = 0; a < 4; ++a)
                    for (int b = 0; b < 4; ++b)
                        spread[a][b] += d[a] * d[b];
            }

            // Multiplying by the spread again and again turns any direction towards that line.
            int widest = 0;
            for (int c = 1; c < 4; ++c)
                if (spread[c][c] > spread[widest][widest])
                    widest = c;
            float axis[4];
            std::copy_n(spread[widest], 4, axis);
            for (int round = 0; round < 4; ++round)
            {
                float next[4] = {}, largest = 0;
                for (int a = 0; a < 4; ++a)
                {
                    for (int b = 0; b < 4; ++b)
                        next[a] += spread[a][b] * axis[b];
                    largest = std::max(largest, std::fabs(next[a]));
                }
                for (int c = 0; c < 4; ++c)
                    axis[c] = largest > 0 ? next[c] / largest : 0;
            }

            const float length = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2] + axis[3] * axis[3];
            float low = 0, high = 0;
            for (int i = 0; i < PixelCount && length > 0; ++i)
            {
                if (!(pixels >> i & 1))
                    continue;
                float along = 0;
                for (int c = 0; c < 4; ++c)
                    along += (block.Values[c][i] - mean[c]) * axis[c];
                low = std::min(low, along / length);
                high = std::max(high, along / length);
            }
            for (int c = 0; c < 4; ++c)
            {
                ends[0][c] = std::clamp(mean[c] + low * axis[c], 0.0f, 255.0f);
                ends[1][c] = std::clamp(mean[c] + high * axis[c], 0.0f, 255.0f);
            }
        }

        // The lowest bit of an end colour isn't stored for each channel.
        enum class LowestBit
        {
            Free,      // It is, after all.
            PerEnd,    // The channels share it.
            PerPair,   // Both ends share it too.
            AlwaysOne  // As PerEnd, but 1 so that alpha can be 255.
        };

        // Rounds an end colour to bits per channel. Returns the error.
        float RoundEnd(const float* color, int bits, bool free, int lowest, int* rounded)
        {
            const int largest = (1 << bits) - 1;
            float error = 0;
            for (int c = 0; c < 4; ++c)
            {
                const float exact = color[c] * largest / 255;
                rounded[c] = free ? int(exact + 0.5f) : std::clamp(int((exact - lowest) * 0.5f + 0.5f), 0, largest / 2) * 2 + lowest;
                const float difference = Expand(rounded[c], bits) - color[c];
                error += difference * difference;
            }
            return error;
        }

        void PickBlends(const Block& block, uint32_t pixels, int endBits, int pickBits, ColorFit& fit)
        {
            const int* blends = pickBits == 4 ? Blends4 : pickBits == 3 ? Blends3 : Blends2;
            const int last = (1 << pickBits) - 1;
            float palette[16][4], direction[4], start[4], length = 0;
            for (int c = 0; c < 4; ++c)
            {
                const int first = Expand(fit.Ends[0][c], endBits), second = Expand(fit.Ends[1][c], endBits);
                for (int k = 0; k <= last; ++k)
                    palette[k][c] = float(Blend(first, second, blends[k]));
                start[c] = float(first);
                direction[c] = float(second - first);
                length += direction[c] * direction[c];
            }
            const float scale = length > 0 ? last / length : 0;

            fit.Error = 0;
            for (int i = 0; i < PixelCount; ++i)
            {
                if (!(pixels >> i & 1))
                    continue;
                float along = 0;
                for (int c = 0; c < 4; ++c)
                    along += (block.Values[c][i] - start[c]) * direction[c];
                const int pick = std::clamp(int(along * scale + 0.5f), 0, last);
                fit.Picks[i] = static_cast<uint8_t>(pick);
                for (int c = 0; c < 4; ++c)
                {
                    const float difference = block.Values[c][i] - palette[pick][c];
                    fit.Error += difference * difference;
                }
            }
        }

        // The best blend for a set of pixels.
        ColorFit FitColors(const Block& block, uint32_t pixels, int endBits, int pickBits, LowestBit lowest)
        {
            const int* blends = pickBits == 4 ? Blends4 : pickBits == 3 ? Blends3 : Blends2;
            float ends[2][4];
            FindLine(block, pixels, ends);
            ColorFit best;
            for (int round = 0; round < 3; ++round)
            {
                ColorFit fit;
                int options[2][2][4];
                float errors[2][2];
                for (int end = 0; end < 2; ++end)
                    for (int bit = 0; bit < 2; ++bit)
                        errors[end][bit] = RoundEnd(ends[end], endBits, lowest == LowestBit::Free, bit, options[end][bit]);
                for (int end = 0; end < 2; ++end)
                {
                    const int bit = lowest == LowestBit::AlwaysOne ? 1
                                    : lowest == LowestBit::PerPair ? errors[0][1] + errors[1][1] < errors[0][0] + errors[1][0]
                                                                   : errors[end][1] < errors[end][0];
                    std::copy_n(options[end][bit], 4, fit.Ends[end]);
                }
                PickBlends(block, pixels, endBits, pickBits, fit);
                if (fit.Error >= best.Error)
                    break;
                best = fit;
                if (best.Error == 0)
                    break;

                float positions[PixelCount];
                for (int i = 0; i < PixelCount; ++i)
                    positions[i] = pixels >> i & 1 ? blends[best.Picks[i]] / 64.0f : -1.0f;
                bool found = true;
                for (int c = 0; c < 4; ++c)
                    found = found && FitEnds(block.Values[c], positions, ends[0][c], ends[1][c]);
                if (!found)
                    break;
            }
            return best;
        }

        // The highest bit of the pick at this place isn't stored, so it must be 0.
        void ClearHighestBit(ColorFit& fit, int place, int pickBits)
        {
            const int last = (1 << pickBits) - 1;
            if (fit.Picks[place] <= last / 2)
                return;
            std::swap(fit.Ends[0], fit.Ends[1]);
            for (uint8_t& pick : fit.Picks)
                pick = static_cast<uint8_t>(last - pick);
        }

        // Mode 6: one blend of 16 steps for colour and alpha together.
        void WriteMode6(ColorFit fit, uint8_t* out)
        {
            ClearHighestBit(fit, 0, 4);
            BitWriter bits(out);
            bits.Write(1 << 6, 7);
            for (int c = 0; c < 4; ++c)
                for (const auto& end : fit.Ends)
                    bits.Write(end[c] >> 1, 7);
            for (const auto& end : fit.Ends)
                bits.Write(end[0] & 1, 1);
            for (int i = 0; i < PixelCount; ++i)
                bits.Write(fit.Picks[i], i ? 4 : 3);
        }

        // Mode 1: the block is split in two, each with its own blend of 8 steps, without alpha.
        // Bit i is set if pixel i belongs to the second part.
        constexpr uint16_t Splits[64] = {
            0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,
            0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,
            0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660,
            0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22
        };
        // The place in the second part where the highest bit of the pick isn't stored.
        constexpr uint8_t SecondPlaces[64] = {
            15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8,  2,  2, 8, 8, 15, 2, 8,  2,  2, 8, 8, 2, 2,
            15, 15, 6,  8,  2,  8,  15, 15, 2,  8,  2,  2,  2,  15, 15, 6,  6,  2, 6,  8,  15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15
        };

        // How far pixels lie from the line that fits them best, from sums over the pixels:
        // r, g, b, rr, gg, bb, rg, rb, gb.
        float DistanceFromLine(const float* sums, float count)
        {
            const float rr = sums[3] - sums[0] * sums[0] / count, gg = sums[4] - sums[1] * sums[1] / count,
                        bb = sums[5] - sums[2] * sums[2] / count, rg = sums[6] - sums[0] * sums[1] / count,
                        rb = sums[7] - sums[0] * sums[2] / count, gb = sums[8] - sums[1] * sums[2] / count;
            float x = rr, y = rg, z = rb;
            if (gg > rr && gg >= bb)
                x = rg, y = gg, z = gb;
            else if (bb > rr)
                x = rb, y = gb, z = bb;
            for (int round = 0; round < 2; ++round)
            {
                const float nx = rr * x + rg * y + rb * z, ny = rg * x + gg * y + gb * z, nz = rb * x + gb * y + bb * z;
                const float scale = 1 / (std::fabs(nx) + std::fabs(ny) + std::fabs(nz) + 1e-9f);
                x = nx * scale, y = ny * scale, z = nz * scale;
            }
            const float length = x * x + y * y + z * z + 1e-9f;
            const float along = (x * (rr * x + rg * y + rb * z) + y * (rg * x + gg * y + gb * z) + z * (rb * x + gb * y + bb * z)) / length;
            return std::max(rr + gg + bb - along, 0.0f);
        }

        int FindSplit(const Block& block)
        {
            float sums[PixelCount][12] = {}, total[12] = {};
            for (int i = 0; i < PixelCount; ++i)
            {
                const float r = block.Values[0][i], g = block.Values[1][i], b = block.Values[2][i];
                const float products[9] = { r, g, b, r * r, g * g, b * b, r * g, r * b, g * b };
                for (int k = 0; k < 9; ++k)
                {
                    sums[i][k] = products[k];
                    total[k] += products[k];
                }
            }
            int best = 0;
            float smallest = FLT_MAX;
            for (int split = 0; split < 64; ++split)
            {
                float first[12], second[12] = {}, count = 0;
                for (int i = 0; i < PixelCount; ++i)
                {
                    if (!(Splits[split] >> i & 1))
                        continue;
                    ++count;
                    for (int k = 0; k < 12; ++k)
                        second[k] += sums[i][k];
                }
                for (int k = 0; k < 12; ++k)
                    first[k] = total[k] - second[k];
                const float distance = DistanceFromLine(first, PixelCount - count) + DistanceFromLine(second, count);
                if (distance < smallest)
                {
                    smallest = distance;
                    best = split;
                }
            }
            return best;
        }

        void WriteMode1(int split, const ColorFit& first, const ColorFit& second, uint8_t* out)
        {
            ColorFit parts[2] = { first, second };
            ClearHighestBit(parts[0], 0, 3);
            ClearHighestBit(parts[1], SecondPlaces[split], 3);
            BitWriter bits(out);
            bits.Write(1 << 1, 2);
            bits.Write(split, 6);
            for (int c = 0; c < 3; ++c)
                for (const ColorFit& part : parts)
                    for (const auto& end : part.Ends)
                        bits.Write(end[c] >> 1, 6);
            for (const ColorFit& part : parts)
                bits.Write(part.Ends[0][0] & 1, 1);
            for (int i = 0; i < PixelCount; ++i)
                bits.Write(parts[Splits[split] >> i & 1].Picks[i], i == 0 || i == SecondPlaces[split] ? 2 : 3);
        }

        // Mode 5: alpha has a blend of its own, but both have only 4 steps.
        void WriteMode5(ColorFit color, ColorFit alpha, uint8_t* out)
        {
            ClearHighestBit(color, 0, 2);
            ClearHighestBit(alpha, 0, 2);
            BitWriter bits(out);
            bits.Write(1 << 5, 8);
            for (int c = 0; c < 3; ++c)
                for (const auto& end : color.Ends)
                    bits.Write(end[c], 7);
            for (const auto& end : alpha.Ends)
                bits.Write(end[3], 8);
            for (const ColorFit* fit : { &color, &alpha })
                for (int i = 0; i < PixelCount; ++i)
                    bits.Write(fit->Picks[i], i ? 2 : 1);
        }

        // A mode 5 blend a third of the way between two close ends can give any value exactly.
        void PackSolid(const Block& block, uint8_t* out)
        {
            ColorFit color, alpha;
            std::fill_n(color.Picks, PixelCount, uint8_t(1));
            for (int c = 0; c < 3; ++c)
            {
                const int value = int(block.Values[c][0]);
                int &first = color.Ends[0][c], &second = color.Ends[1][c];
                first = second = std::max(value / 2 - 1, 0);
                while (Blend(Expand(first, 7), Expand(second, 7), Blends2[1]) != value)
                {
                    // Tries second = first - 1, first and first + 1 before the next first.
                    if (second <= first && second < 127)
                        ++second;
                    else
                        second = first++;
                }
            }
            alpha.Ends[0][3] = alpha.Ends[1][3] = int(block.Values[3][0]);
            WriteMode5(color, alpha, out);
        }

        void PackColors(const Block& block, uint8_t* out)
        {
            bool solid = true, opaque = true;
            for (int i = 0; i < PixelCount; ++i)
            {
                for (int c = 0; c < 4; ++c)
                    solid = solid && block.Values[c][i] == block.Values[c][0];
                opaque = opaque && block.Values[3][i] == 255;
            }
            if (solid)
            {
                PackSolid(block, out);
                return;
            }

            // Mode 6 is good for most blocks. The others cost more time, and help where the pixels
            // don't lie along one line. An error of 1 level in each channel is not worth it.
            constexpr float GoodEnough = PixelCount * 3;
            const ColorFit whole = FitColors(block, 0xffff, 8, 4, opaque ? LowestBit::AlwaysOne : LowestBit::PerEnd);
            if (whole.Error > GoodEnough && opaque)
            {
                const int split = FindSplit(block);
                const ColorFit first = FitColors(block, ~Splits[split] & 0xffff, 7, 3, LowestBit::PerPair);
                const ColorFit second = FitColors(block, Splits[split], 7, 3, LowestBit::PerPair);
                if (first.Error + second.Error < whole.Error)
                {
                    WriteMode1(split, first, second, out);
                    return;
                }
            }
            else if (whole.Error > GoodEnough)
            {
                Block onlyColor = block, onlyAlpha = {};
                std::fill_n(onlyColor.Values[3], PixelCount, 0.0f);
                std::copy_n(block.Values[3], PixelCount, onlyAlpha.Values[3]);
                const ColorFit color = FitColors(onlyColor, 0xffff, 7, 2, LowestBit::Free);
                const ColorFit alpha = FitColors(onlyAlpha, 0xffff, 8, 2, LowestBit::Free);
                if (color.Error + alpha.Error < whole.Error)
                {
                    WriteMode5(color, alpha, out);
                    return;
                }
            }
            WriteMode6(whole, out);
        }

    }

    std::vector<uint8_t> CompressBlocks(TextureFormat format, const uint8_t* rgba, uint32_t width, uint32_t height)
    {
        const size_t columns = (width + 3) / 4, rows = (height + 3) / 4, size = format == TextureFormat::BC4 ? 8 : 16;
        std::vector<uint8_t> blocks(columns * rows * size);
        ParallelFor(rows, [&](size_t row) {
            for (size_t column = 0; column < columns; ++column)
            {
                Block block;
                for (uint32_t i = 0; i < PixelCount; ++i)
                {
                    const size_t x = std::min<size_t>(column * 4 + i % 4, width - 1), y = std::min<size_t>(row * 4 + i / 4, height - 1);
                    for (int c = 0; c < 4; ++c)
                        block.Values[c][i] = rgba[(y * width + x) * 4 + c];
                }
                uint8_t* out = &blocks[(row * columns + column) * size];
                if (format == TextureFormat::BC7)
                    PackColors(block, out);
                else
                    PackChannel(block.Values[0], out);
                if (format == TextureFormat::BC5)
                    PackChannel(block.Values[1], out + 8);
            }
        });
        return blocks;
    }

}
