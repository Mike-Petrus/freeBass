#pragma once

#include "renderer/depthbuffer.h"
#include "renderer/framebuffer.h"
#include <SDL3/SDL_events.h>

namespace game {

	// Minimal interface decoupling the SDL3 presentation host from scene/game modes.
	class ISceneMode {
	  public:
		virtual ~ISceneMode() = default;

		virtual const char* Name() const = 0;
		virtual void HandleEvent(const SDL_Event& event) = 0;
		virtual void Update(float deltaTime, const bool* keyState) = 0;
		virtual void Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) = 0;
	};

} // namespace game
