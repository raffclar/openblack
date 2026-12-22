/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "MobileObjectRecord.h"

#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs;

namespace
{
/// A row of the table: a row of the info struct, or an extra row of the loaded info file after them. The info of the
/// base game has no extra rows.
const GMobileObjectInfo* RowIn(const InfoConstants& info, size_t row)
{
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
	return info::MobileObjectRowIn(info, extras, row);
}
} // namespace

std::optional<components::MobileObject> mobile_object_record::FromRow(const InfoConstants& info, int32_t row)
{
	if (row == k_FootballRow)
	{
		return components::MobileObject {.type = info.ball.mobileType, .footballRecord = true};
	}
	if (row < 0 || RowIn(info, static_cast<size_t>(row)) == nullptr)
	{
		return std::nullopt;
	}
	return components::MobileObject {.type = static_cast<MobileObjectInfo>(row)};
}

int32_t mobile_object_record::Row(const components::MobileObject& mobile)
{
	return mobile.footballRecord ? k_FootballRow : static_cast<int32_t>(mobile.type);
}

const GMobileObjectInfo* mobile_object_record::Of(const InfoConstants& info, const openblack::info::InfoExtras* extras,
                                                  const components::MobileObject& mobile)
{
	if (mobile.footballRecord)
	{
		return &info.ball;
	}
	if (static_cast<int32_t>(mobile.type) < 0)
	{
		return nullptr;
	}
	return openblack::info::MobileObjectRowIn(info, extras, static_cast<size_t>(mobile.type));
}

const GMobileObjectInfo* mobile_object_record::Of(const InfoConstants& info, const components::MobileObject& mobile)
{
	return Of(info, Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr, mobile);
}

mobile_object_record::Class mobile_object_record::ClassOf(MobileObjectInfo row, MobileObjectInfo kind)
{
	if (row == MobileObjectInfo::LumpOfPoo)
	{
		return Class::Poo;
	}
	switch (kind)
	{
	case MobileObjectInfo::Crop:
		return Class::Crop;
	case MobileObjectInfo::Creed:
		return Class::Creed;
	default:
		return Class::Plain;
	}
}

mobile_object_record::Class mobile_object_record::ClassOf(const InfoConstants& info, const components::MobileObject& mobile)
{
	const auto* record = Of(info, mobile);
	if (record == nullptr)
	{
		return Class::Plain;
	}
	// The poo is known by its row, so the record of the football is never poo
	return ClassOf(mobile.footballRecord ? MobileObjectInfo::None : mobile.type, record->mobileType);
}
