/*
** gl_bc7decode.cpp
** Software BC7 (BPTC UNORM) texture decoder fallback for OpenGL drivers without GL_ARB_texture_compression_bptc
**
**   - Khronos GL_ARB_texture_compression_bptc:
**     https://registry.khronos.org/OpenGL/extensions/ARB/ARB_texture_compression_bptc.txt
**   - Microsoft Direct3D 11 BC7 Format:
**     https://learn.microsoft.com/en-us/windows/win32/direct3d11/bc7-format
**
** License: GNU General Public License v3 or later.
*/

#include "gl_bc7decode.h"

#include <algorithm>
#include <cstring>

namespace OpenGLRenderer
{

struct BC7ModeDesc
{
	uint8_t subsetCount;
	uint8_t partitionBits;
	uint8_t rotationBits;
	uint8_t indexSelectionBits;
	uint8_t colorBits;
	uint8_t alphaBits;
	bool hasEndpointPBits;
	bool hasSharedPBits;
	uint8_t primaryIndexBits;
	uint8_t secondaryIndexBits;
};

static const BC7ModeDesc BC7Modes[8] = {
	{ 3, 4, 0, 0, 4, 0, true,  false, 3, 0 },
	{ 2, 6, 0, 0, 6, 0, false, true,  3, 0 },
	{ 3, 6, 0, 0, 5, 0, false, false, 2, 0 },
	{ 2, 6, 0, 0, 7, 0, true,  false, 2, 0 },
	{ 1, 0, 2, 1, 5, 6, false, false, 2, 3 },
	{ 1, 0, 2, 0, 7, 8, false, false, 2, 2 },
	{ 1, 0, 0, 0, 7, 7, true,  false, 4, 0 },
	{ 2, 6, 0, 0, 5, 5, true,  false, 2, 0 },
};

// [fuji] 2-subset partition table packed 1 bit per texel (64 partitions x 16 texels)
static const uint16_t BC7PartitionTable2[64] = {
	0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80,
	0xC800, 0xFFEC, 0xFE80, 0xE800, 0xFFE8, 0xFF00, 0xFFF0, 0xF000,
	0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE,
	0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C,
	0xAAAA, 0xF0F0, 0x5A5A, 0x33CC, 0x3C3C, 0x55AA, 0x9696, 0xA55A,
	0x73CE, 0x13C8, 0x324C, 0x3BDC, 0x6996, 0xC33C, 0x9966, 0x0660,
	0x0272, 0x04E4, 0x4E40, 0x2720, 0xC936, 0x936C, 0x39C6, 0x639C,
	0x9336, 0x9CC6, 0x817E, 0xE718, 0xCCF0, 0x0FCC, 0x7744, 0xEE22,
};

// [fuji] 3-subset partition table packed 2 bits per texel (64 partitions x 16 texels)
static const uint32_t BC7PartitionTable3[64] = {
	0xAA685050u, 0x6A5A5040u, 0x5A5A4200u, 0x5450A0A8u, 0xA5A50000u, 0xA0A05050u, 0x5555A0A0u, 0x5A5A5050u,
	0xAA550000u, 0xAA555500u, 0xAAAA5500u, 0x90909090u, 0x94949494u, 0xA4A4A4A4u, 0xA9A59450u, 0x2A0A4250u,
	0xA5945040u, 0x0A425054u, 0xA5A5A500u, 0x55A0A0A0u, 0xA8A85454u, 0x6A6A4040u, 0xA4A45000u, 0x1A1A0500u,
	0x0050A4A4u, 0xAAA59090u, 0x14696914u, 0x69691400u, 0xA08585A0u, 0xAA821414u, 0x50A4A450u, 0x6A5A0200u,
	0xA9A58000u, 0x5090A0A8u, 0xA8A09050u, 0x24242424u, 0x00AA5500u, 0x24924924u, 0x24499224u, 0x50A50A50u,
	0x500AA550u, 0xAAAA4444u, 0x66660000u, 0xA5A0A5A0u, 0x50A050A0u, 0x69286928u, 0x44AAAA44u, 0x66666600u,
	0xAA444444u, 0x54A854A8u, 0x95809580u, 0x96969600u, 0xA85454A8u, 0x80959580u, 0xAA141414u, 0x96960000u,
	0xAAAA1414u, 0xA05050A0u, 0xA0A5A5A0u, 0x96000000u, 0x40804080u, 0xA9A8A9A8u, 0xAAAAAA44u, 0x2A4A5254u,
};

static const uint8_t BC7AnchorIndex2[64] = {
	15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
	15,  2,  8,  2,  2,  8,  8, 15,  2,  8,  2,  2,  8,  8,  2,  2,
	15, 15,  6,  8,  2,  8, 15, 15,  2,  8,  2,  2,  2, 15, 15,  6,
	 6,  2,  6,  8, 15, 15,  2,  2, 15, 15, 15, 15, 15,  2,  2, 15,
};

static const uint8_t BC7AnchorIndex3Subset1[64] = {
	 3,  3, 15, 15,  8,  3, 15, 15,  8,  8,  6,  6,  6,  5,  3,  3,
	 3,  3,  8, 15,  3,  3,  6, 10,  5,  8,  8,  6,  8,  5, 15, 15,
	 8, 15,  3,  5,  6, 10,  8, 15, 15,  3, 15,  5, 15, 15, 15, 15,
	 3, 15,  5,  5,  5,  8,  5, 10,  5, 10,  8, 13, 15, 12,  3,  3,
};

static const uint8_t BC7AnchorIndex3Subset2[64] = {
	15,  8,  8,  3, 15, 15,  3,  8, 15, 15, 15, 15, 15, 15, 15,  8,
	15,  8, 15,  3, 15,  8, 15,  8,  3, 15,  6, 10, 15, 15, 10,  8,
	15,  3, 15, 10, 10,  8,  9, 10,  6, 15,  8, 15,  3,  6,  6,  8,
	15,  3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,  3, 15, 15,  8,
};

static const uint8_t BC7Weights2[4] = { 0, 21, 43, 64 };
static const uint8_t BC7Weights3[8] = { 0, 9, 18, 27, 37, 46, 55, 64 };
static const uint8_t BC7Weights4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

class BC7BitReader
{
public:
	explicit BC7BitReader(const uint8_t block[16])
	{
		std::memcpy(&lowBits, block, sizeof(lowBits));
		std::memcpy(&highBits, block + sizeof(lowBits), sizeof(highBits));
	}

	uint32_t Read(int bitCount)
	{
		if (bitCount == 0)
			return 0;

		const uint32_t mask = (1u << bitCount) - 1u;
		uint32_t value = 0;

		if (bitOffset < 64)
		{
			value = static_cast<uint32_t>(lowBits >> bitOffset);
			if (bitOffset + bitCount > 64)
				value |= static_cast<uint32_t>(highBits << (64 - bitOffset));
		}
		else
		{
			value = static_cast<uint32_t>(highBits >> (bitOffset - 64));
		}

		bitOffset += bitCount;
		return value & mask;
	}

private:
	uint64_t lowBits = 0;
	uint64_t highBits = 0;
	int bitOffset = 0;
};

static int FindBlockMode(uint8_t firstByte)
{
	if (firstByte == 0)
		return -1;

	int mode = 0;
	while (((firstByte >> mode) & 1u) == 0)
		mode++;
	return mode;
}

static uint8_t ExpandTo8Bits(uint32_t value, int bitCount)
{
	value <<= (8 - bitCount);
	value |= value >> bitCount;
	return static_cast<uint8_t>(value);
}

static uint8_t InterpolateChannel(uint8_t endpoint0, uint8_t endpoint1, uint8_t weight)
{
	return static_cast<uint8_t>(((64 - weight) * endpoint0 + weight * endpoint1 + 32) >> 6);
}

static const uint8_t* GetWeightTable(int indexBits)
{
	if (indexBits == 2)
		return BC7Weights2;
	if (indexBits == 3)
		return BC7Weights3;
	return BC7Weights4;
}

static int GetTexelSubset(int subsetCount, uint32_t partition, int texelIndex)
{
	if (subsetCount == 2)
		return static_cast<int>((BC7PartitionTable2[partition] >> texelIndex) & 1u);
	if (subsetCount == 3)
		return static_cast<int>((BC7PartitionTable3[partition] >> (2 * texelIndex)) & 3u);
	return 0;
}

static void ReadEndpoints(BC7BitReader& reader, const BC7ModeDesc& mode, uint8_t endpointsOut[6][4])
{
	uint32_t rawEndpoints[6][4] = {};
	const int endpointCount = mode.subsetCount * 2;

	for (int channel = 0; channel < 3; channel++)
	{
		for (int i = 0; i < endpointCount; i++)
			rawEndpoints[i][channel] = reader.Read(mode.colorBits);
	}

	if (mode.alphaBits > 0)
	{
		for (int i = 0; i < endpointCount; i++)
			rawEndpoints[i][3] = reader.Read(mode.alphaBits);
	}

	int colorPrecision = mode.colorBits;
	int alphaPrecision = mode.alphaBits;

	if (mode.hasEndpointPBits)
	{
		for (int i = 0; i < endpointCount; i++)
		{
			const uint32_t pBit = reader.Read(1);
			for (int channel = 0; channel < 3; channel++)
				rawEndpoints[i][channel] = (rawEndpoints[i][channel] << 1) | pBit;
			if (mode.alphaBits > 0)
				rawEndpoints[i][3] = (rawEndpoints[i][3] << 1) | pBit;
		}
		colorPrecision++;
		if (mode.alphaBits > 0)
			alphaPrecision++;
	}
	else if (mode.hasSharedPBits)
	{
		for (int subset = 0; subset < mode.subsetCount; subset++)
		{
			const uint32_t pBit = reader.Read(1);
			for (int channel = 0; channel < 3; channel++)
			{
				rawEndpoints[subset * 2][channel] = (rawEndpoints[subset * 2][channel] << 1) | pBit;
				rawEndpoints[subset * 2 + 1][channel] = (rawEndpoints[subset * 2 + 1][channel] << 1) | pBit;
			}
		}
		colorPrecision++;
	}

	for (int i = 0; i < endpointCount; i++)
	{
		for (int channel = 0; channel < 3; channel++)
			endpointsOut[i][channel] = ExpandTo8Bits(rawEndpoints[i][channel], colorPrecision);
		endpointsOut[i][3] = (mode.alphaBits > 0) ? ExpandTo8Bits(rawEndpoints[i][3], alphaPrecision) : 255;
	}
}

static void ReadIndices(BC7BitReader& reader, const BC7ModeDesc& mode, uint32_t partition, uint8_t primaryOut[16], uint8_t secondaryOut[16])
{
	int anchor1 = -1;
	int anchor2 = -1;
	if (mode.subsetCount == 2)
	{
		anchor1 = BC7AnchorIndex2[partition];
	}
	else if (mode.subsetCount == 3)
	{
		anchor1 = BC7AnchorIndex3Subset1[partition];
		anchor2 = BC7AnchorIndex3Subset2[partition];
	}

	for (int texel = 0; texel < 16; texel++)
	{
		const bool isAnchor = (texel == 0 || texel == anchor1 || texel == anchor2);
		const int bits = isAnchor ? (mode.primaryIndexBits - 1) : mode.primaryIndexBits;
		primaryOut[texel] = static_cast<uint8_t>(reader.Read(bits));
	}

	if (mode.secondaryIndexBits > 0)
	{
		for (int texel = 0; texel < 16; texel++)
		{
			const int bits = (texel == 0) ? (mode.secondaryIndexBits - 1) : mode.secondaryIndexBits;
			secondaryOut[texel] = static_cast<uint8_t>(reader.Read(bits));
		}
	}
}

static void ApplyChannelRotation(uint32_t rotation, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a)
{
	switch (rotation)
	{
		case 1: std::swap(a, r); break;
		case 2: std::swap(a, g); break;
		case 3: std::swap(a, b); break;
		default: break;
	}
}

static void DecodeBC7Block(const uint8_t block[16], uint8_t outRGBA[64])
{
	const int modeIndex = FindBlockMode(block[0]);
	if (modeIndex < 0)
	{
		std::memset(outRGBA, 0, 64);
		return;
	}

	const BC7ModeDesc& mode = BC7Modes[modeIndex];
	BC7BitReader reader(block);
	reader.Read(modeIndex + 1);

	const uint32_t partition = reader.Read(mode.partitionBits);
	const uint32_t rotation = reader.Read(mode.rotationBits);
	const uint32_t indexSelection = reader.Read(mode.indexSelectionBits);

	uint8_t endpoints[6][4];
	ReadEndpoints(reader, mode, endpoints);

	uint8_t primaryIndices[16] = {};
	uint8_t secondaryIndices[16] = {};
	ReadIndices(reader, mode, partition, primaryIndices, secondaryIndices);

	const uint8_t* primaryWeights = GetWeightTable(mode.primaryIndexBits);
	const uint8_t* secondaryWeights = (mode.secondaryIndexBits > 0) ? GetWeightTable(mode.secondaryIndexBits) : nullptr;

	for (int texel = 0; texel < 16; texel++)
	{
		const int subset = GetTexelSubset(mode.subsetCount, partition, texel);
		const uint8_t* ep0 = endpoints[subset * 2];
		const uint8_t* ep1 = endpoints[subset * 2 + 1];

		uint8_t colorWeight = primaryWeights[primaryIndices[texel]];
		uint8_t alphaWeight = colorWeight;

		if (secondaryWeights != nullptr)
		{
			if (indexSelection == 0)
			{
				alphaWeight = secondaryWeights[secondaryIndices[texel]];
			}
			else
			{
				colorWeight = secondaryWeights[secondaryIndices[texel]];
				alphaWeight = primaryWeights[primaryIndices[texel]];
			}
		}

		uint8_t r = InterpolateChannel(ep0[0], ep1[0], colorWeight);
		uint8_t g = InterpolateChannel(ep0[1], ep1[1], colorWeight);
		uint8_t b = InterpolateChannel(ep0[2], ep1[2], colorWeight);
		uint8_t a = InterpolateChannel(ep0[3], ep1[3], alphaWeight);
		ApplyChannelRotation(rotation, r, g, b, a);

		uint8_t* dst = outRGBA + texel * 4;
		dst[0] = r;
		dst[1] = g;
		dst[2] = b;
		dst[3] = a;
	}
}

void DecodeBC7Image(const uint8_t* src, int width, int height, uint8_t* dstRGBA)
{
	const int blocksX = std::max(1, (width + 3) / 4);
	const int blocksY = std::max(1, (height + 3) / 4);
	uint8_t blockRGBA[64];

	for (int blockY = 0; blockY < blocksY; blockY++)
	{
		const int copyHeight = std::min(4, height - blockY * 4);
		for (int blockX = 0; blockX < blocksX; blockX++)
		{
			const int copyWidth = std::min(4, width - blockX * 4);
			const size_t blockOffset = (static_cast<size_t>(blockY) * blocksX + blockX) * 16u;
			DecodeBC7Block(src + blockOffset, blockRGBA);

			for (int row = 0; row < copyHeight; row++)
			{
				const size_t dstOffset = (static_cast<size_t>(blockY * 4 + row) * width + blockX * 4) * 4u;
				std::memcpy(dstRGBA + dstOffset, blockRGBA + static_cast<size_t>(row) * 16u, static_cast<size_t>(copyWidth) * 4u);
			}
		}
	}
}

}
