#pragma once

#include "music_core/chords.h"
#include "music_core/clock.h"
#include "music_core/dark_techno_stage.h"
#include "music_core/genre_library.h"
#include "music_core/harmony_theory.h"
#include "music_core/motif_composer.h"
#include "music_core/pitch.h"
#include "music_core/rhythm.h"
#include "music_core/song_director.h"
#include "music_core/stage_blueprint.h"
#include "music_core/theory_composer.h"
#include "music_core/timing_theory.h"

#include <string_view>

namespace music_core {

	inline constexpr int kApiVersion = 1;

	// Returns the compiled music_core API version.
	int ApiVersion() noexcept;

	// Returns the library identifier string.
	std::string_view LibraryName() noexcept;

} // namespace music_core
