/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstring>

#include <vector>

#include <L3DFile.h>
#include <gtest/gtest.h>

using namespace openblack::l3d;

namespace
{
constexpr uint32_t k_TooMany = 0x10000000;
constexpr uint32_t k_NoSkins = 0xFFFFFFFF;

template <typename T>
void Append(std::vector<uint8_t>& data, const T& value)
{
	const auto at = data.size();
	data.resize(at + sizeof(T));
	std::memcpy(&data[at], &value, sizeof(T));
}

/// The parts of a small model: one submesh with one primitive, which has one triangle
struct FakeModel
{
	L3DHeader header {};
	L3DSubmeshHeader submesh {};
	L3DPrimitiveHeader primitive {};
	/// What comes after the triangle, at the offset of the additional data
	std::vector<uint8_t> additional;

	FakeModel()
	{
		std::memcpy(header.magic.data(), "L3D0", 4);
		header.submeshCount = 1;
		header.submeshOffsetsOffset = sizeof(L3DHeader);
		header.skinOffsetsOffset = k_NoSkins;
		submesh.numPrimitives = 1;
		submesh.primitivesOffset = At(sizeof(uint32_t) + sizeof(L3DSubmeshHeader));
		primitive.numVertices = 3;
		primitive.verticesOffset = submesh.primitivesOffset + sizeof(uint32_t) + sizeof(L3DPrimitiveHeader);
		primitive.numTriangles = 1;
		primitive.trianglesOffset = primitive.verticesOffset + 3 * sizeof(L3DVertex);
	}

	static uint32_t At(size_t afterHeader) { return static_cast<uint32_t>(sizeof(L3DHeader) + afterHeader); }

	[[nodiscard]] uint32_t AdditionalOffset() const { return primitive.trianglesOffset + 3 * sizeof(uint16_t); }

	[[nodiscard]] std::vector<uint8_t> Bytes() const
	{
		std::vector<uint8_t> data;
		auto sized = header;
		sized.size = static_cast<uint32_t>(AdditionalOffset() + additional.size());
		Append(data, sized);
		Append(data, At(sizeof(uint32_t)));
		Append(data, submesh);
		Append(data, static_cast<uint32_t>(submesh.primitivesOffset + sizeof(uint32_t)));
		Append(data, primitive);
		data.resize(data.size() + 3 * sizeof(L3DVertex));
		for (const uint16_t index : {0, 1, 2})
		{
			Append(data, index);
		}
		data.insert(data.end(), additional.begin(), additional.end());
		return data;
	}
};

L3DResult Read(const FakeModel& model)
{
	L3DFile file;
	return file.Open(model.Bytes());
}
} // namespace

TEST(L3DSizes, ASmallModelLoads)
{
	L3DFile file;
	ASSERT_EQ(file.Open(FakeModel().Bytes()), L3DResult::Success);
	EXPECT_EQ(file.GetVertices().size(), 3U);
	EXPECT_EQ(file.GetIndices(), (std::vector<uint16_t> {0, 1, 2}));
}

TEST(L3DSizes, ACountOfTheHeaderThatTheFileCannotHoldIsAnError)
{
	FakeModel model;
	model.header.submeshCount = k_TooMany;
	EXPECT_EQ(Read(model), L3DResult::ErrBadSubmeshOffset);
	model = {};
	model.header.skinCount = k_TooMany;
	EXPECT_EQ(Read(model), L3DResult::ErrBadSkinOffset);
	model = {};
	model.header.extraDataCount = k_TooMany;
	EXPECT_EQ(Read(model), L3DResult::ErrBadPointsOffset);
}

TEST(L3DSizes, ACountOfASubmeshThatTheFileCannotHoldIsAnError)
{
	FakeModel model;
	model.submesh.numPrimitives = k_TooMany;
	EXPECT_EQ(Read(model), L3DResult::ErrBadPrimitiveOffset);
	model = {};
	model.submesh.numBones = k_TooMany;
	EXPECT_EQ(Read(model), L3DResult::ErrBadBoneOffset);
}

TEST(L3DSizes, ACountOfAPrimitiveThatTheFileCannotHoldIsAnError)
{
	FakeModel model;
	model.primitive.numVertices = k_TooMany;
	EXPECT_EQ(Read(model), L3DResult::ErrBadVertexOffset);
	model = {};
	model.primitive.numTriangles = k_TooMany;
	EXPECT_EQ(Read(model), L3DResult::ErrBadTriangleOffset);
	model = {};
	model.primitive.numGroups = k_TooMany;
	EXPECT_EQ(Read(model), L3DResult::ErrBadVertexGroupOffset);
	model = {};
	model.primitive.numVertexBlends = k_TooMany;
	EXPECT_EQ(Read(model), L3DResult::ErrBadBlendOffset);
}

TEST(L3DSizes, AFootprintLargerThanTheFileIsAnError)
{
	FakeModel model;
	model.header.flags = static_cast<L3DMeshFlags>(static_cast<uint32_t>(L3DMeshFlags::ContainsLandscapeFeature));
	model.header.footprintDataOffset = model.AdditionalOffset();
	Append(model.additional, L3DFootprintHeader {.count = 0, .offset = 0, .size = k_TooMany, .width = 0, .height = 0});
	EXPECT_EQ(Read(model), L3DResult::ErrBadFootprintOffset);
	// A block smaller than its own header
	model.additional.clear();
	Append(model.additional, L3DFootprintHeader {.count = 0, .offset = 0, .size = 4, .width = 0, .height = 0});
	EXPECT_EQ(Read(model), L3DResult::ErrBadFootprintOffset);
	// The product of these sides does not fit in 32 bits
	model.additional.clear();
	Append(model.additional, L3DFootprintHeader {.count = 1, .offset = 0, .size = 64, .width = 0x10000, .height = 0x10000});
	model.additional.resize(64);
	EXPECT_EQ(Read(model), L3DResult::ErrBadFootprintTextureOffset);
}
