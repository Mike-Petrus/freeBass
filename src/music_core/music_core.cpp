#include "music_core/music_core.h"

namespace music_core {

	int ApiVersion() noexcept {
		return kApiVersion;
	}

	std::string_view LibraryName() noexcept {
		return "music_core";
	}

} // namespace music_core
