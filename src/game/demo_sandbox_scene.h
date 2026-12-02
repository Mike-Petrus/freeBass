#pragma once

#include "game/scene_mode.h"
#include "scene/camera.h"
#include "scene/mesh.h"

namespace game {

	// Isolated Phase 8 four-cube Blinn-Phong demo sandbox with interactive orbit camera.
	class DemoSandboxScene final : public ISceneMode {
	  public:
		DemoSandboxScene(int screenWidth, int screenHeight);

		const char* Name() const override;
		void HandleEvent(const SDL_Event& event) override;
		void Update(float deltaTime, const bool* keyState) override;
		void Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) override;

	  private:
		Mesh m_cube;
		Camera m_camera;
	};

} // namespace game
