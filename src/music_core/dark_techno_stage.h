#pragma once

#include "music_core/stage_blueprint.h"

#include <cstdint>

namespace music {

	// Composes the World 1 / Stage 1 Dark Techno 64-bar StageBlueprint from a deterministic run seed.
	StageBlueprint ComposeDarkTechnoStage(uint32_t seed) noexcept;

} // namespace music
