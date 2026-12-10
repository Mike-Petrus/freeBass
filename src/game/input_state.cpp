#include "game/input_state.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

namespace game {

	namespace {

		float NormalizeAxis(Sint16 raw) noexcept {
			if (raw == -32768) {
				return -1.0f;
			}
			return std::clamp(static_cast<float>(raw) / 32767.0f, -1.0f, 1.0f);
		}

		float NormalizeTrigger(Sint16 raw) noexcept {
			return std::clamp(static_cast<float>(raw) / 32767.0f, 0.0f, 1.0f);
		}

	} // namespace

	InputController::~InputController() {
		Shutdown();
	}

	void InputController::Init() {
		SDL_GetMouseState(&mouseX_, &mouseY_);
		TryAttachFirstGamepad();
	}

	void InputController::Shutdown() {
		if (gamepad_ != nullptr && SDL_WasInit(SDL_INIT_GAMEPAD) != 0) {
			SDL_CloseGamepad(gamepad_);
		}
		gamepad_ = nullptr;
		gamepadInstanceId_ = 0;
	}

	void InputController::TryAttachFirstGamepad() {
		if (gamepad_ != nullptr || SDL_WasInit(SDL_INIT_GAMEPAD) == 0) {
			return;
		}

		int count = 0;
		SDL_JoystickID* ids = SDL_GetGamepads(&count);
		if (ids == nullptr) {
			return;
		}

		for (int i = 0; i < count; ++i) {
			SDL_Gamepad* pad = SDL_OpenGamepad(ids[i]);
			if (pad != nullptr) {
				gamepad_ = pad;
				gamepadInstanceId_ = static_cast<uint32_t>(SDL_GetGamepadID(pad));
				break;
			}
		}

		SDL_free(ids);
	}

	void InputController::DetachGamepad() {
		if (gamepad_ != nullptr && SDL_WasInit(SDL_INIT_GAMEPAD) != 0) {
			SDL_CloseGamepad(gamepad_);
		}
		gamepad_ = nullptr;
		gamepadInstanceId_ = 0;
		prevLeftTriggerHeld_ = false;
		prevSouthHeld_ = false;
		prevNorthHeld_ = false;
		prevWestHeld_ = false;
		prevEastHeld_ = false;
		prevLeftShoulderHeld_ = false;
		prevRightShoulderHeld_ = false;
		prevStartHeld_ = false;
	}

	void InputController::HandleEvent(const SDL_Event& event) {
		switch (event.type) {
		case SDL_EVENT_GAMEPAD_ADDED:
			if (gamepad_ == nullptr) {
				SDL_Gamepad* pad = SDL_OpenGamepad(event.gdevice.which);
				if (pad != nullptr) {
					gamepad_ = pad;
					gamepadInstanceId_ = static_cast<uint32_t>(SDL_GetGamepadID(pad));
				}
			}
			break;

		case SDL_EVENT_GAMEPAD_REMOVED:
			if (gamepad_ != nullptr &&
				static_cast<uint32_t>(event.gdevice.which) == gamepadInstanceId_) {
				DetachGamepad();
				TryAttachFirstGamepad();
			}
			break;

		case SDL_EVENT_MOUSE_MOTION:
			mouseX_ = event.motion.x;
			mouseY_ = event.motion.y;
			if (std::abs(event.motion.xrel) > 0.5f || std::abs(event.motion.yrel) > 0.5f) {
				usingGamepadAim_ = false;
			}
			break;

		case SDL_EVENT_MOUSE_BUTTON_DOWN:
			mouseX_ = event.button.x;
			mouseY_ = event.button.y;
			usingGamepadAim_ = false;
			if (event.button.button == SDL_BUTTON_RIGHT) {
				pendingDash_ = true;
				pendingBarrelRoll_ = true;
			} else if (event.button.button == SDL_BUTTON_MIDDLE) {
				pendingSpecial_ = true;
			}
			break;

		case SDL_EVENT_KEY_DOWN:
			if (!event.key.repeat) {
				if (event.key.key == SDLK_SPACE) {
					pendingDash_ = true;
					pendingLoopLock_ = true;
				} else if (event.key.key == SDLK_4) {
					pendingLoopLock_ = true;
				} else if (event.key.key == SDLK_Q) {
					pendingBusCycle_ = static_cast<int8_t>(std::clamp(static_cast<int>(pendingBusCycle_) - 1, -1, 1));
				} else if (event.key.key == SDLK_E) {
					pendingSpecial_ = true;
					pendingBusCycle_ = static_cast<int8_t>(std::clamp(static_cast<int>(pendingBusCycle_) + 1, -1, 1));
				} else if (event.key.key == SDLK_1) {
					pendingFilterToggle_ = true;
				} else if (event.key.key == SDLK_3) {
					pendingFill_ = true;
				} else if (event.key.key == SDLK_LSHIFT || event.key.key == SDLK_RSHIFT) {
					pendingBarrelRoll_ = true;
				} else if (event.key.key == SDLK_F) {
					pendingAutoFireToggle_ = true;
				} else if (event.key.key == SDLK_RETURN ||
						   event.key.key == SDLK_KP_ENTER ||
						   event.key.key == SDLK_R) {
					pendingRestart_ = true;
				}
			}
			break;

		default:
			break;
		}
	}

	InputState InputController::Poll(const bool* keyState, float playerScreenX, float playerScreenY) {
		InputState state{};
		state.gamepadConnected = (gamepad_ != nullptr);

		// 1. Movement: WASD + Left Stick (combined & clamped to unit circle)
		float kbMoveX = 0.0f;
		float kbMoveY = 0.0f;
		if (keyState != nullptr) {
			if (keyState[SDL_SCANCODE_D]) {
				kbMoveX += 1.0f;
			}
			if (keyState[SDL_SCANCODE_A]) {
				kbMoveX -= 1.0f;
			}
			if (keyState[SDL_SCANCODE_W]) {
				kbMoveY += 1.0f;
			}
			if (keyState[SDL_SCANCODE_S]) {
				kbMoveY -= 1.0f;
			}
		}
		const Vec2f kbMoveNorm = NormalizeVec2(kbMoveX, kbMoveY);

		Vec2f stickMove{};
		Vec2f stickAim{};
		float r2Trigger = 0.0f;
		float l2Trigger = 0.0f;
		bool rightTriggerHeld = false;
		bool rightShoulderHeld = false;
		bool leftTriggerHeld = false;
		bool leftShoulderHeld = false;
		bool southHeld = false;
		bool northHeld = false;
		bool westHeld = false;
		bool eastHeld = false;
		bool dpadLeftHeld = false;
		bool dpadRightHeld = false;
		bool dpadUpHeld = false;
		bool dpadDownHeld = false;
		bool startHeld = false;

		if (gamepad_ != nullptr) {
			const float rawLX = NormalizeAxis(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_LEFTX));
			const float rawLY = -NormalizeAxis(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_LEFTY));
			stickMove = ApplyRadialDeadzone(rawLX, rawLY, kStickDeadzone);

			const float rawRX = NormalizeAxis(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHTX));
			const float rawRY = -NormalizeAxis(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHTY));
			stickAim = ApplyRadialDeadzone(rawRX, rawRY, kStickDeadzone);

			r2Trigger = NormalizeTrigger(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
			l2Trigger = NormalizeTrigger(SDL_GetGamepadAxis(gamepad_, SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
			rightTriggerHeld = (r2Trigger > kTriggerThreshold);
			leftTriggerHeld = (l2Trigger > kTriggerThreshold);

			rightShoulderHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
			leftShoulderHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
			southHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_SOUTH);
			northHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_NORTH);
			westHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_WEST);
			eastHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_EAST);
			dpadLeftHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
			dpadRightHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
			dpadUpHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_DPAD_UP);
			dpadDownHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
			startHeld = SDL_GetGamepadButton(gamepad_, SDL_GAMEPAD_BUTTON_START);
		}

		float combinedMoveX = kbMoveNorm.x + stickMove.x;
		float combinedMoveY = kbMoveNorm.y + stickMove.y;
		const float combinedLenSq = combinedMoveX * combinedMoveX + combinedMoveY * combinedMoveY;
		if (combinedLenSq > 1.0f) {
			const float invLen = 1.0f / std::sqrt(combinedLenSq);
			combinedMoveX *= invLen;
			combinedMoveY *= invLen;
		}
		state.moveX = combinedMoveX;
		state.moveY = combinedMoveY;

		// 2. Aiming: auto-switch between Right Stick and Mouse cursor
		const float stickAimLenSq = stickAim.x * stickAim.x + stickAim.y * stickAim.y;
		if (stickAimLenSq > 0.0f) {
			usingGamepadAim_ = true;
			const Vec2f dir = NormalizeVec2(stickAim.x, stickAim.y);
			if (dir.x != 0.0f || dir.y != 0.0f) {
				lastAimX_ = dir.x;
				lastAimY_ = dir.y;
			}
		} else if (!usingGamepadAim_) {
			float curMouseX = mouseX_;
			float curMouseY = mouseY_;
			SDL_GetMouseState(&curMouseX, &curMouseY);
			mouseX_ = curMouseX;
			mouseY_ = curMouseY;
			const Vec2f mouseDir = ComputeMouseAimWorld(mouseX_, mouseY_, playerScreenX, playerScreenY);
			if (mouseDir.x != 0.0f || mouseDir.y != 0.0f) {
				lastAimX_ = mouseDir.x;
				lastAimY_ = mouseDir.y;
			}
		}

		state.aimX = lastAimX_;
		state.aimY = lastAimY_;
		state.usingGamepadAim = usingGamepadAim_;

		// 3. Actions (held + rising-edge pressed)
		const SDL_MouseButtonFlags mouseButtons = SDL_GetMouseState(nullptr, nullptr);
		const bool mouseLeftHeld = (mouseButtons & SDL_BUTTON_LMASK) != 0u;

		const bool fireHeld = mouseLeftHeld || rightTriggerHeld || rightShoulderHeld;
		state.fireHeld = fireHeld;
		state.firePressed = fireHeld && !prevFireHeld_;
		prevFireHeld_ = fireHeld;

		const bool leftTriggerEdge = leftTriggerHeld && !prevLeftTriggerHeld_;
		const bool leftShoulderEdge = leftShoulderHeld && !prevLeftShoulderHeld_;
		const bool rightShoulderEdge = rightShoulderHeld && !prevRightShoulderHeld_;
		const bool southEdge = southHeld && !prevSouthHeld_;
		const bool northEdge = northHeld && !prevNorthHeld_;
		const bool westEdge = westHeld && !prevWestHeld_;
		const bool eastEdge = eastHeld && !prevEastHeld_;
		const bool startEdge = startHeld && !prevStartHeld_;

		prevLeftTriggerHeld_ = leftTriggerHeld;
		prevLeftShoulderHeld_ = leftShoulderHeld;
		prevRightShoulderHeld_ = rightShoulderHeld;
		prevSouthHeld_ = southHeld;
		prevNorthHeld_ = northHeld;
		prevWestHeld_ = westHeld;
		prevEastHeld_ = eastHeld;
		prevStartHeld_ = startHeld;

		state.dashPressed = pendingDash_ || leftTriggerEdge || leftShoulderEdge || southEdge;
		state.specialPressed = pendingSpecial_ || northEdge;
		state.restartPressed = pendingRestart_ || startEdge || southEdge;

		// 4. v2.0 Ship-as-Mixer 1D Rail, Volume & Deck Controls
		float railX = stickMove.x;
		if (keyState != nullptr) {
			if (keyState[SDL_SCANCODE_D] || keyState[SDL_SCANCODE_RIGHT]) {
				railX += 1.0f;
			}
			if (keyState[SDL_SCANCODE_A] || keyState[SDL_SCANCODE_LEFT]) {
				railX -= 1.0f;
			}
		}
		if (dpadRightHeld) {
			railX += 1.0f;
		}
		if (dpadLeftHeld) {
			railX -= 1.0f;
		}
		state.railMoveX = std::clamp(railX, -1.0f, 1.0f);

		float volRate = 0.0f;
		float trigVolRate = 0.0f;
		float bonusY = stickMove.y;
		if (keyState != nullptr) {
			if (keyState[SDL_SCANCODE_W] || keyState[SDL_SCANCODE_UP]) {
				volRate += 1.0f;
				bonusY += 1.0f;
			}
			if (keyState[SDL_SCANCODE_S] || keyState[SDL_SCANCODE_DOWN]) {
				volRate -= 1.0f;
				bonusY -= 1.0f;
			}
		}
		if (dpadUpHeld) {
			bonusY += 1.0f;
		}
		if (dpadDownHeld) {
			bonusY -= 1.0f;
		}
		if (r2Trigger > 0.12f) {
			volRate += r2Trigger;
			trigVolRate += r2Trigger;
		}
		if (l2Trigger > 0.12f) {
			volRate -= l2Trigger;
			trigVolRate -= l2Trigger;
		}
		state.bonusMoveY = std::clamp(bonusY, -1.0f, 1.0f);
		state.volumeRate = std::clamp(volRate, -1.0f, 1.0f);
		state.triggerVolumeRate = std::clamp(trigVolRate, -1.0f, 1.0f);

		const int busDelta = static_cast<int>(pendingBusCycle_) +
							 (rightShoulderEdge ? 1 : 0) -
							 (leftShoulderEdge ? 1 : 0);
		state.busCycleDelta = static_cast<int8_t>(std::clamp(busDelta, -1, 1));

		const bool key2Held = (keyState != nullptr) && keyState[SDL_SCANCODE_2];
		state.filterTogglePressed = pendingFilterToggle_ || westEdge;
		state.perfPadHeld = key2Held || northHeld;
		state.fillPressed = pendingFill_ || eastEdge;
		state.loopLockPressed = pendingLoopLock_ || southEdge;

		// 5. v3.0 Action-Score Pure Arcade Movement, Fire, Barrel-Roll & Auto-Fire Toggle
		float arcKbX = 0.0f;
		float arcKbY = 0.0f;
		if (keyState != nullptr) {
			if (keyState[SDL_SCANCODE_D] || keyState[SDL_SCANCODE_RIGHT]) {
				arcKbX += 1.0f;
			}
			if (keyState[SDL_SCANCODE_A] || keyState[SDL_SCANCODE_LEFT]) {
				arcKbX -= 1.0f;
			}
			if (keyState[SDL_SCANCODE_W] || keyState[SDL_SCANCODE_UP]) {
				arcKbY += 1.0f;
			}
			if (keyState[SDL_SCANCODE_S] || keyState[SDL_SCANCODE_DOWN]) {
				arcKbY -= 1.0f;
			}
		}
		if (dpadRightHeld) {
			arcKbX += 1.0f;
		}
		if (dpadLeftHeld) {
			arcKbX -= 1.0f;
		}
		if (dpadUpHeld) {
			arcKbY += 1.0f;
		}
		if (dpadDownHeld) {
			arcKbY -= 1.0f;
		}
		const Vec2f arcKbNorm = NormalizeVec2(arcKbX, arcKbY);
		float arcX = arcKbNorm.x + stickMove.x;
		float arcY = arcKbNorm.y + stickMove.y;
		const float arcLenSq = arcX * arcX + arcY * arcY;
		if (arcLenSq > 1.0f) {
			const float invArcLen = 1.0f / std::sqrt(arcLenSq);
			arcX *= invArcLen;
			arcY *= invArcLen;
		}
		state.arcadeMoveX = arcX;
		state.arcadeMoveY = arcY;
		state.arcadeFireHeld = mouseLeftHeld || rightTriggerHeld ||
							   (keyState != nullptr && keyState[SDL_SCANCODE_SPACE]);
		state.arcadeBarrelRollPressed = pendingBarrelRoll_ || leftShoulderEdge || rightShoulderEdge || southEdge;
		state.autoFireTogglePressed = pendingAutoFireToggle_;

		pendingDash_ = false;
		pendingSpecial_ = false;
		pendingRestart_ = false;
		pendingBusCycle_ = 0;
		pendingFilterToggle_ = false;
		pendingFill_ = false;
		pendingLoopLock_ = false;
		pendingBarrelRoll_ = false;
		pendingAutoFireToggle_ = false;

		return state;
	}

} // namespace game
