#pragma once
// Unpacks BC4, BC5 and the BC7 modes that the engine writes, by the rules in the Khronos Data
// Format Specification. A GPU does this in hardware.

#include "Pillar/Renderer/Texture.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace AssetTests {

    class BlockDecoder
    {
    public:
        // One level as 4 bytes per pixel. Channels that the format doesn't have are 0, and alpha 255.
        static std::vector<uint8_t> Decode(Pillar::TextureFormat format, const std::vector<uint8_t>& level, uint32_t width, uint32_t height)
        {
            using Pillar::TextureFormat;
            if (format == TextureFormat::RGBA8)
                return level;
            const uint32_t size = format == TextureFormat::BC4 ? 8 : 16, columns = (width + 3) / 4;
            EXPECT_EQ(level.size(), size_t(columns) * ((height + 3) / 4) * size);
            std::vector<uint8_t> rgba(size_t(width) * height * 4);
            for (uint32_t y = 0; y < height; ++y)
            {
                for (uint32_t x = 0; x < width; ++x)
                {
                    const uint8_t* block = &level[(size_t(y / 4) * columns + x / 4) * size];
                    const int place = y % 4 * 4 + x % 4;
                    uint8_t* pixel = &rgba[(size_t(y) * width + x) * 4];
                    pixel[3] = 255;
                    if (format == TextureFormat::BC7)
                        DecodeBC7(block, place, pixel);
                    else
                        pixel[0] = DecodeChannel(block, place);
                    if (format == TextureFormat::BC5)
                        pixel[1] = DecodeChannel(block + 8, place);
                }
            }
            return rgba;
        }

    private:
        static int GetBits(const uint8_t* block, int first, int count)
        {
            int value = 0;
            for (int i = 0; i < count; ++i)
                value |= (block[(first + i) / 8] >> (first + i) % 8 & 1) << i;
            return value;
        }

        static uint8_t DecodeChannel(const uint8_t* block, int place)
        {
            const int a = block[0], b = block[1], pick = GetBits(block, 16 + place * 3, 3), steps = a > b ? 7 : 5;
            if (pick < 2)
                return static_cast<uint8_t>(pick ? b : a);
            if (pick > steps)
                return pick == 6 ? 0 : 255;
            return static_cast<uint8_t>(float(a * (steps - pick + 1) + b * (pick - 1)) / steps + 0.5f);
        }

        // To 8 bits, with the highest bits repeated at the end.
        static int Expand(int value, int bits) { return value << (8 - bits) | value >> (2 * bits - 8); }

        // count bits per pixel from first on. The picks at place 0 and other have one bit less.
        static int GetPick(const uint8_t* block, int first, int count, int place, int other = 0)
        {
            const int position = first + place * count - (place > 0) - (other > 0 && place > other);
            return GetBits(block, position, count - (place == 0 || (other > 0 && place == other)));
        }

        static uint8_t Blend(int a, int b, int pick, int pickBits)
        {
            static constexpr int Shares[3][16] = { { 0, 21, 43, 64 }, { 0, 9, 18, 27, 37, 46, 55, 64 },
                                                   { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 } };
            const int share = Shares[pickBits - 2][pick];
            return static_cast<uint8_t>(((64 - share) * a + share * b + 32) >> 6);
        }

        static void DecodeBC7(const uint8_t* block, int place, uint8_t* pixel)
        {
            int mode = 0;
            while (mode < 8 && !GetBits(block, mode, 1))
                ++mode;
            if (mode == 6)
            {
                const int pick = GetPick(block, 65, 4, place);
                for (int c = 0; c < 4; ++c)
                    pixel[c] = Blend(GetBits(block, 7 + c * 14, 7) * 2 + GetBits(block, 63, 1),
                                     GetBits(block, 14 + c * 14, 7) * 2 + GetBits(block, 64, 1), pick, 4);
            }
            else if (mode == 5)
            {
                EXPECT_EQ(GetBits(block, 6, 2), 0) << "rotation";
                for (int c = 0; c < 3; ++c)
                    pixel[c] = Blend(Expand(GetBits(block, 8 + c * 14, 7), 7), Expand(GetBits(block, 15 + c * 14, 7), 7),
                                     GetPick(block, 66, 2, place), 2);
                pixel[3] = Blend(GetBits(block, 50, 8), GetBits(block, 58, 8), GetPick(block, 97, 2, place), 2);
            }
            else if (mode == 1)
            {
                static constexpr uint16_t Splits[64] = {
                    0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,
                    0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,
                    0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660,
                    0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22 };
                static constexpr uint8_t SecondPlaces[64] = {
                    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8,  2,  2, 8, 8, 15, 2, 8,  2,  2, 8, 8, 2, 2,
                    15, 15, 6,  8,  2,  8,  15, 15, 2,  8,  2,  2,  2,  15, 15, 6,  6,  2, 6,  8,  15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15 };
                const int split = GetBits(block, 2, 6), part = Splits[split] >> place & 1;
                const int pick = GetPick(block, 82, 3, place, SecondPlaces[split]), lowest = GetBits(block, 80 + part, 1);
                for (int c = 0; c < 3; ++c)
                    pixel[c] = Blend(Expand(GetBits(block, 8 + c * 24 + part * 12, 6) * 2 + lowest, 7),
                                     Expand(GetBits(block, 14 + c * 24 + part * 12, 6) * 2 + lowest, 7), pick, 3);
            }
            else
                ADD_FAILURE() << "BC7 mode " << mode << " is not expected";
        }
    };

}
