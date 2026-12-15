/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>

#include <memory>

#include "Camera.h"
#include "CameraModel.h"

namespace openblack
{

/// A reference to a camera model that a camera owns. A system that gives its model to the camera keeps this, not a
/// pointer. A script, the temple, a new land or a load can put a different model on the camera at any time, and the
/// model of the system then possibly goes. When the model goes, the reference is empty. It stays empty when a new
/// model gets the same memory.
template <typename Model>
class CameraModelRef
{
public:
	CameraModelRef() = default;
	explicit CameraModelRef(Model& model)
	    : _model(&model)
	    , _life(model.GetLife())
	{
	}

	/// The model, also while it waits below a different model. None when the model is gone.
	[[nodiscard]] Model* Get() const { return _life.expired() ? nullptr : _model; }
	/// The model, when it is the current model of the camera
	[[nodiscard]] Model* On(const Camera& camera) const
	{
		auto* model = Get();
		return model != nullptr && &camera.GetModel() == model ? model : nullptr;
	}
	void Reset() { *this = {}; }

	[[nodiscard]] Model* operator->() const { return Get(); }
	[[nodiscard]] bool operator==(std::nullptr_t) const { return Get() == nullptr; }

private:
	Model* _model {nullptr};
	std::weak_ptr<const CameraModel::Life> _life;
};

} // namespace openblack
