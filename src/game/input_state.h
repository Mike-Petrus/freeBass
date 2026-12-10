#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

union SDL_Event;
struct SDL_Gamepad;

namespace game {

	inline constexpr float kStickDeadzone = 0.15f;
	inline constexpr float kTriggerThreshold = 0.35f;

	struct Vec2f {
		float x = 0.0f;
		float y = 0.0f;
	};

	// Applies a circular radial deadzone and rescales [deadzone, 1.0] -> [0.0, 1.0],
	// clamping the outer magnitude to 1.0f.
	inline Vec2f ApplyRadialDeadzone(float rawX, float rawY, float deadzone = kStickDeadzone) noexcept {
		const float clampedDeadzone = std::clamp(deadzone, 0.0f, 0.99f);
		const float lenSq = rawX * rawX + rawY * rawY;
		if (lenSq <= clampedDeadzone * clampedDeadzone) {
			return Vec2f{ 0.0f, 0.0f };
		}

		const float len = std::sqrt(lenSq);
		const float normalizedMag = std::min((len - clampedDeadzone) / (1.0f - clampedDeadzone), 1.0f);
		const float scale = normalizedMag / len;
		return Vec2f{ rawX * scale, rawY * scale };
	}

	inline Vec2f NormalizeVec2(float x, float y, float epsilon = 1e-4f) noexcept {
		const float lenSq = x * x + y * y;
		if (lenSq <= epsilon * epsilon) {
			return Vec2f{ 0.0f, 0.0f };
		}
		const float invLen = 1.0f / std::sqrt(lenSq);
		return Vec2f{ x * invLen, y * invLen };
	}

	// Converts screen-space mouse coordinates (Y-down) relative to player screen position
	// into a normalized Y-up world aim vector.
	inline Vec2f ComputeMouseAimWorld(float mouseX,
									  float mouseY,
									  float playerScreenX,
									  float playerScreenY) noexcept {
		const float dx = mouseX - playerScreenX;
		const float dyWorld = -(mouseY - playerScreenY);
		return NormalizeVec2(dx, dyWorld);
	}

	struct InputState {
		float moveX = 0.0f; // [-1, 1], +X right
		float moveY = 0.0f; // [-1, 1], +Y up
		float aimX = 0.0f;	// Normalized aim X, +X right
		float aimY = 1.0f;	// Normalized aim Y, +Y up
		bool usingGamepadAim = false;
		bool gamepadConnected = false;
		bool fireHeld = false;
		bool firePressed = false;
		bool dashPressed = false;
		bool specialPressed = false;
		bool restartPressed = false;

		// v2.0 Ship-as-Mixer controls (additive, zero overlap with v1 fields)
		float railMoveX = 0.0f;         // [-1, 1], +X right
		float bonusMoveY = 0.0f;        // [-1, 1], +Y up during unlocked 2D bonus flight
		float volumeRate = 0.0f;        // [-1, 1], +1 raise / -1 lower (W/S, Up/Down, R2/L2)
		float triggerVolumeRate = 0.0f; // [-1, 1], Gamepad R2/L2 only (conflict-free during 2D flight)
		int8_t busCycleDelta = 0;       // -1 (Q/L1) or +1 (E/R1)
		bool filterTogglePressed = false; // Tap: 1 or Gamepad West (Square) -> per-bus latch filter/FX
		bool perfPadHeld = false;         // Hold/Tap: 2 or Gamepad North (Triangle) -> momentary perf pad
		bool fillPressed = false;         // Tap: 3 or Gamepad East (Circle) -> track-specific fill
		bool loopLockPressed = false;     // Tap: Space / 4 or Gamepad South (Cross) -> count-in looper

		// v3.0 Action-Score pure arcade controls (WASD/Arrows/Stick/D-Pad, Space/LMB/R2, Shift/RMB/L1/R1/Cross)
		float arcadeMoveX = 0.0f;
		float arcadeMoveY = 0.0f;
		bool arcadeFireHeld = false;
		bool arcadeBarrelRollPressed = false;
		bool autoFireTogglePressed = false;
	};

	// Unified Keyboard+Mouse and SDL_Gamepad (DualSense / standard) twin-stick input handler.
	class InputController {
	public:
		InputController() noexcept = default;
		~InputController();

		InputController(const InputController&) = delete;
		InputController& operator=(const InputController&) = delete;
		InputController(InputController&&) = delete;
		InputController& operator=(InputController&&) = delete;

		// Scans already-connected gamepads and attaches the first available one.
		void Init();

		// Closes any open SDL_Gamepad handle safely before SDL_Quit.
		void Shutdown();

		void HandleEvent(const SDL_Event& event);
		InputState Poll(const bool* keyState, float playerScreenX, float playerScreenY);

		bool IsGamepadConnected() const noexcept { return gamepad_ != nullptr; }

	private:
		void TryAttachFirstGamepad();
		void DetachGamepad();

		SDL_Gamepad* gamepad_ = nullptr;
		uint32_t gamepadInstanceId_ = 0;

		float lastAimX_ = 0.0f;
		float lastAimY_ = 1.0f;
		float mouseX_ = 640.0f;
		float mouseY_ = 360.0f;
		bool usingGamepadAim_ = false;

		// Edge-triggered states accumulated between Poll() calls
		bool pendingDash_ = false;
		bool pendingSpecial_ = false;
		bool pendingRestart_ = false;
		int8_t pendingBusCycle_ = 0;
		bool pendingFilterToggle_ = false;
		bool pendingFill_ = false;
		bool pendingLoopLock_ = false;
		bool pendingBarrelRoll_ = false;
		bool pendingAutoFireToggle_ = false;
		bool prevFireHeld_ = false;
		bool prevLeftTriggerHeld_ = false;
		bool prevSouthHeld_ = false;
		bool prevNorthHeld_ = false;
		bool prevWestHeld_ = false;
		bool prevEastHeld_ = false;
		bool prevLeftShoulderHeld_ = false;
		bool prevRightShoulderHeld_ = false;
		bool prevStartHeld_ = false;
	};

} // namespace game
