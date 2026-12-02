#include "game/demo_sandbox_scene.h"
#include "math/transform.h"
#include "renderer/rasterizer.h"
#include "scene/light.h"
#include "scene/material.h"
#include <cmath>
#include <numbers>

namespace {

	constexpr float PI = std::numbers::pi_v<float>;

	// Camera constraints
	constexpr float ORBIT_SENSITIVITY = 0.005f; // Radians per pixel dragged
	constexpr float PAN_SENSITIVITY = 0.005f;	// World units per pixel dragged
	constexpr float ZOOM_SENSITIVITY = 0.5f;	// World units per scroll tick
	constexpr float KEY_PAN_SPEED = 3.0f;		// World units/sec for WASD

	// --------------------------------------------------
	// Phase 8 Scene: Multi-Material Showcase & Interactive Camera (Milestone 1)
	//
	// Renders four independently animated instances of the canonical unit cube
	// mesh with distinct Blinn-Phong Material presets (glossy red, matte teal,
	// polished yellow, and satin blue), lit by a single World-Space PointLight
	// and inspected via an interactive spherical orbit camera.
	// --------------------------------------------------
	void RenderPhase8Scene(Framebuffer& fb, Depthbuffer& db, const Camera& camera, const Mesh& cube, float time) {
		using namespace math;

		Mat4f view = camera.GetViewMatrix();
		Mat4f proj = camera.GetPerspectiveMatrix();
		const Vec3f& camPos = camera.GetPosition();

		// Elevated point light centered slightly right of origin for balanced 1/r^2 falloff across all 4 cubes
		PointLight light = {
			Vec3f{0.5f, 4.0f, 3.5f},
			Vec3f{25.0f, 25.0f, 25.0f},
			Vec3f{0.15f, 0.15f, 0.15f}};

		// Cube 1 (Center): Glossy red plastic spinning steadily at the world origin
		Mat4f redModel = mul(RotateY(time * 0.9f), RotateX(time * 0.55f), Scale({1.2f, 1.2f, 1.2f}));
		Material redMaterial = {
			Vec3f{0.8f, 0.18f, 0.2f},
			Vec3f{0.8f, 0.18f, 0.2f},
			Vec3f{1.0f, 1.0f, 1.0f},
			64.0f};

		// Cube 2 (Orbiting): Matte teal cube orbiting and intersecting the center cube
		Vec3f tealPos = {
			std::cos(time * 1.2f) * 1.15f,
			std::sin(time * 1.2f) * 0.4f,
			std::sin(time * 1.2f) * 1.15f};
		Mat4f tealRot = mul(RotateZ(time * 1.3f), RotateY(-time * 0.85f));
		Mat4f tealModel = mul(Translate(tealPos), tealRot, Scale({0.8f, 0.8f, 0.8f}));
		Material tealMaterial = {
			Vec3f{0.18f, 0.68f, 0.68f},
			Vec3f{0.18f, 0.68f, 0.68f},
			Vec3f{0.15f, 0.15f, 0.15f},
			6.0f};

		// Cube 3 (Left): Polished yellow with a tinted metallic specular highlight
		Vec3f yellowPos = {-2.25f, 0.35f + std::sin(time * 1.1f) * 0.25f, -0.4f};
		Mat4f yellowRot = mul(RotateY(-time * 0.75f), RotateZ(time * 0.5f));
		Mat4f yellowModel = mul(Translate(yellowPos), yellowRot, Scale({0.95f, 0.95f, 0.95f}));
		Material yellowMaterial = {
			Vec3f{0.85f, 0.65f, 0.15f},
			Vec3f{0.85f, 0.65f, 0.15f},
			Vec3f{1.0f, 0.85f, 0.4f},
			96.0f};

		// Cube 4 (Right): Blue cube with a broader, softer highlight
		Vec3f bluePos = {2.25f, -0.3f + std::cos(time * 0.95f) * 0.25f, 0.5f};
		Mat4f blueRot = mul(RotateX(time * 0.8f), RotateY(time * 0.65f));
		Mat4f blueModel = mul(Translate(bluePos), blueRot, Scale({0.95f, 0.95f, 0.95f}));
		Material blueMaterial = {
			Vec3f{0.2f, 0.38f, 0.85f},
			Vec3f{0.2f, 0.38f, 0.85f},
			Vec3f{0.6f, 0.75f, 1.0f},
			16.0f};

		// Reuse the single canonical cube mesh across all four draw calls
		gfx::RenderMesh(fb, db, cube, redModel, view, proj, camPos, redMaterial, light);
		gfx::RenderMesh(fb, db, cube, tealModel, view, proj, camPos, tealMaterial, light);
		gfx::RenderMesh(fb, db, cube, yellowModel, view, proj, camPos, yellowMaterial, light);
		gfx::RenderMesh(fb, db, cube, blueModel, view, proj, camPos, blueMaterial, light);
	}

} // namespace

namespace game {

	DemoSandboxScene::DemoSandboxScene(int screenWidth, int screenHeight)
		: m_cube(CreateCube()),
		  m_camera(
			  math::Vec3f{0.0f, 1.8f, 5.5f},
			  math::Vec3f{0.0f, 0.0f, 0.0f},
			  math::Vec3f{0.0f, 1.0f, 0.0f},
			  70.0f * PI / 180.0f,
			  static_cast<float>(screenWidth) / static_cast<float>(screenHeight),
			  0.1f,
			  100.0f) {}

	const char* DemoSandboxScene::Name() const {
		return "Demo Sandbox";
	}

	void DemoSandboxScene::HandleEvent(const SDL_Event& event) {
		switch (event.type) {
		case SDL_EVENT_KEY_DOWN:
			if (event.key.key == SDLK_R) {
				m_camera.Reset();
			}
			break;

		case SDL_EVENT_MOUSE_MOTION:
			if (event.motion.state & SDL_BUTTON_LMASK) {
				// Mouse 1 drag: pan camera parallel to the screen plane
				m_camera.Pan(-event.motion.xrel * PAN_SENSITIVITY, event.motion.yrel * PAN_SENSITIVITY);
			}
			if (event.motion.state & SDL_BUTTON_RMASK) {
				// Mouse 2 drag: orbit camera around target
				m_camera.Orbit(-event.motion.xrel * ORBIT_SENSITIVITY, event.motion.yrel * ORBIT_SENSITIVITY);
			}
			break;

		case SDL_EVENT_MOUSE_WHEEL:
			// Scroll up (positive y) zooms closer by reducing distance
			m_camera.Zoom(-event.wheel.y * ZOOM_SENSITIVITY);
			break;

		default:
			break;
		}
	}

	void DemoSandboxScene::Update(float deltaTime, const bool* keyState) {
		if (!keyState) {
			return;
		}

		float panRight = 0.0f;
		float panUp = 0.0f;

		if (keyState[SDL_SCANCODE_W]) {
			panUp += KEY_PAN_SPEED * deltaTime;
		}
		if (keyState[SDL_SCANCODE_S]) {
			panUp -= KEY_PAN_SPEED * deltaTime;
		}
		if (keyState[SDL_SCANCODE_D]) {
			panRight += KEY_PAN_SPEED * deltaTime;
		}
		if (keyState[SDL_SCANCODE_A]) {
			panRight -= KEY_PAN_SPEED * deltaTime;
		}

		if (panRight != 0.0f || panUp != 0.0f) {
			m_camera.Pan(panRight, panUp);
		}
	}

	void DemoSandboxScene::Render(Framebuffer& fb, Depthbuffer& db, float elapsedSeconds) {
		fb.Clear(0x1A1A2EFF);
		db.Clear(1.0f);
		RenderPhase8Scene(fb, db, m_camera, m_cube, elapsedSeconds);
	}

} // namespace game
