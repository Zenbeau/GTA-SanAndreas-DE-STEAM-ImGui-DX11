#define WIN32_LEAN_AND_MEAN
#include "globals.h"
#include "Flight.h"
#include "TrainerLog.h"
#include "../ext/MinHook/MinHook.h"
#include <cmath>

bool pSpeed_Flag = false;
bool pFly_Flag = false;
float playerSpeed{ 0.55f };
bool vSpeed_Flag = false;
bool vFly_Flag = false;
bool controllerVehicleFlyActive{};
float vehicleSpeed{ 0.60f };


static FlyControllerInput GetFlyControllerInput()
{
	FlyControllerInput input;
	if (ShowMenu || GetForegroundWindow() != window)
		return input;

	XINPUT_STATE state{};
	if (!TrainerInputCapture::ReadFlightControllerState(state))
		return input;

	const XINPUT_GAMEPAD& pad = state.Gamepad;
	input.connected = true;
	input.move = (pad.wButtons & XINPUT_GAMEPAD_A) != 0;
	input.ascend = (pad.wButtons & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0;
	input.descend = (pad.wButtons & XINPUT_GAMEPAD_DPAD_DOWN) != 0;

	const float x = static_cast<float>(pad.sThumbLX);
	const float y = static_cast<float>(pad.sThumbLY);
	const float magnitude = std::sqrt(x * x + y * y);
	if (magnitude > XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE)
	{
		const float amount = (magnitude - XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) /
			(32767.0f - XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
		const float scale = (amount < 1.0f ? amount : 1.0f) / magnitude;
		input.stickX = x * scale;
		input.stickY = y * scale;
	}
	return input;
}

// Flight commands are applied on the game thread. Positions are moved only by
// the native physics/collision solver, never by Fly writing matrix coordinates.

FlightGravityState playerFlightGravity, vehicleFlightGravity;
std::atomic<bool> flightCleanupComplete{ false };

// Serialize flight state inspection with the two game-thread callbacks.
static SRWLOCK flightStateLock = SRWLOCK_INIT;
static std::atomic<DWORD> flightGameThreadId{ 0 };
struct FlightStateScope
{
    FlightStateScope() { AcquireSRWLockExclusive(&flightStateLock); }
    ~FlightStateScope() { ReleaseSRWLockExclusive(&flightStateLock); }
};

static uintptr_t GetOccupiedPlayerVehicle()
{
	const uintptr_t player = Get_Player_Object();
	// Verified in Player_UpdateCurrentVehicle (+1186CB0). The vehicle pointer
	// alone remains populated after exiting; bInVehicle must also be checked.
	return player && (*(DWORD*)(player + 0x634) & 0x100) ?
		*(uintptr_t*)(player + 0x7C8) : 0;
}

static void ReleaseFlightGravity(FlightGravityState& state)
{
	if (state.entity)
	{
		DWORD& flags = *(DWORD*)(state.entity + 0x78);
		flags = (flags & ~2u) | (state.originallyEnabled ? 2u : 0u);
		*(float*)(state.entity + 0x84) = 0.0f;
		using CleanReference = void(__fastcall*)(uintptr_t, uintptr_t*);
		reinterpret_cast<CleanReference>(moduleBase + 0x1174420)(state.entity, &state.entity);
	}
	state = {};
}

static bool HoldFlightGravity(FlightGravityState& state, uintptr_t entity)
{
	if (state.entity != entity)
	{
		ReleaseFlightGravity(state);
		state.entity = entity;
		state.originallyEnabled = (*(DWORD*)(entity + 0x78) & 2) != 0;
		using RegisterReference = void(__fastcall*)(uintptr_t, uintptr_t*, bool);
		reinterpret_cast<RegisterReference>(moduleBase + 0x11740B0)(entity, &state.entity, false);
		// RegisterReference can fail if the game's reference pool is full.
		// In that case leave gravity intact and retain no unregistered pointer.
		bool registered = false;
		uintptr_t node = *(uintptr_t*)(entity + 0x40);
		for (int count = 0; node && count < 1024; ++count)
		{
			if (*(uintptr_t*)(node + 8) == reinterpret_cast<uintptr_t>(&state.entity))
			{
				registered = true;
				break;
			}
			node = *(uintptr_t*)node;
		}
		if (!registered)
		{
			state = {};
			return false;
		}
	}
	// Only bApplyGravity changes. Collision, collision forces and world
	// registration remain enabled. Verified in CPhysical_ProcessControl.
	*(DWORD*)(entity + 0x78) &= ~2u;
	return true;
}

// Trainer input bypasses game capture, so gate movement keys explicitly.
static bool FlightKeyDown(int key)
{
    return !ShowMenu && GetForegroundWindow() == window &&
        (GetAsyncKeyState(key) & 0x8000) != 0;
}

static float GetFlightSpeed(float speed)
{
	if (FlightKeyDown('T')) speed *= 2.0f;
	else if (FlightKeyDown('G')) speed *= 0.5f;
	return speed;
}

static void GetFlightCameraHeading(float& x, float& y)
{
	x = *(float*)(moduleBase + 0x50695B0);
	y = *(float*)(moduleBase + 0x50695B4);
	const float length = std::sqrt(x * x + y * y);
	if (std::isfinite(length) && length > 0.0001f)
	{
		x /= length;
		y /= length;
	}
	else
	{
		x = 0.0f;
		y = 1.0f;
	}
}

static void SetFlightHorizontalVelocity(uintptr_t entity, float speed, float x, float y)
{
	const float length = std::sqrt(x * x + y * y);
	if (!std::isfinite(length)) return;
	// Combining keyboard and controller must not bypass the velocity bound.
	const float scale = length > 1.0f ? speed / length : speed;
	*(float*)(entity + 0x7C) = x * scale;
	*(float*)(entity + 0x80) = y * scale;
}

static void SetLevelVehicleHeading(uintptr_t matrix, float forwardX, float forwardY);
uintptr_t playerFlightMovementEntity = 0;
bool playerFlightMovementApplied = false;

static bool PlayerHasGroundContact(uintptr_t player, uintptr_t matrix)
{
	if ((*(DWORD*)(player + 0x634) & 1) != 0) return true;
	// The ped collision model has a min Z of -1.0 in the current game.
	// Read the model instead of assuming that height for every player skin.
	using GetColModel = uintptr_t(__fastcall*)(uintptr_t);
	const uintptr_t colModel = ((GetColModel)(moduleBase + 0x1132900))(player);
	if (!colModel) return false;
	const float minZ = *(float*)(colModel + 0x08);
	if (!std::isfinite(minZ) || minZ > 0.0f || minZ < -10.0f) return false;
	float origin[3] = { *(float*)(matrix + 0x30), *(float*)(matrix + 0x34),
		*(float*)(matrix + 0x38) };
	alignas(16) float contact[20] = {};
	uintptr_t hitEntity = 0;
	using VerticalLine = bool(__fastcall*)(const float*, float, void*, uintptr_t*,
		bool, bool, bool, bool, bool, bool, void*);
	uintptr_t& ignoredEntity = *(uintptr_t*)(moduleBase + 0x523A8D8);
	const uintptr_t previousIgnored = ignoredEntity;
	ignoredEntity = player;
	const bool hit = ((VerticalLine)(moduleBase + 0x118CFF0))(origin,
		origin[2] + minZ - 0.10f, contact, &hitEntity,
		true, true, false, true, true, false, nullptr);
	ignoredEntity = previousIgnored;
	return hit && std::isfinite(contact[2]) && std::isfinite(contact[6]) &&
		contact[6] >= 0.5f && origin[2] + minZ - contact[2] <= 0.10f &&
		*(float*)(player + 0x84) <= 0.0f;
}

static void PlayerFly_Function()
{
	const uintptr_t player = Get_Player_Object();
	const uintptr_t matrix = player ? *(uintptr_t*)(player + 0x18) : 0;
	if (!matrix || GetOccupiedPlayerVehicle())
	{
		ReleaseFlightGravity(playerFlightGravity);
		playerFlightMovementEntity = 0;
		playerFlightMovementApplied = false;
		return;
	}
	if (playerFlightMovementEntity != player)
	{
		playerFlightMovementEntity = player;
		playerFlightMovementApplied = false;
	}
	const FlyControllerInput controller = GetFlyControllerInput();
	const float speed = GetFlightSpeed(playerSpeed);
	float forwardX, forwardY;
	GetFlightCameraHeading(forwardX, forwardY);
	const bool keyboardForward = FlightKeyDown(VK_LSHIFT);
	const float x = controller.move ? controller.stickX : 0.0f;
	const float y = (keyboardForward ? 1.0f : 0.0f) + (controller.move ? controller.stickY : 0.0f);
	const float directionX = forwardX * y + forwardY * x;
	const float directionY = forwardY * y - forwardX * x;
	const bool moving = pSpeed_Flag && (directionX != 0.0f || directionY != 0.0f);
	const bool up = pFly_Flag && ((FlightKeyDown(VK_SPACE)) || controller.ascend);
	const bool down = pFly_Flag && ((FlightKeyDown(VK_CAPITAL)) || controller.descend);
	const bool grounded = PlayerHasGroundContact(player, matrix);
	if (!pFly_Flag)
		ReleaseFlightGravity(playerFlightGravity);
	else if (grounded && !up)
	{
		// Retain native standing and gravity for horizontal movement on the floor.
		// Only ascent leaves standing; releasing movement on ground stops sliding.
		ReleaseFlightGravity(playerFlightGravity);
		*(float*)(player + 0x84) = (*(DWORD*)(player + 0x634) & 1) ? 0.0f : -0.02f;
	}
	else
	{
		if (!HoldFlightGravity(playerFlightGravity, player)) return;
		if (up) *(DWORD*)(player + 0x634) &= ~1u;
		const float flySpeed = GetFlightSpeed(playerSpeed);
		*(float*)(player + 0x84) = up ? flySpeed : (down ? -flySpeed : 0.0f);
	}
	if (moving)
	{
		SetFlightHorizontalVelocity(player, speed, directionX, directionY);
		// CPed_UpdatePosition (+121CEB0) constructs forward=(-sin(h),cos(h)).
		// Keep current/target headings and the collision/render matrix in agreement.
		const float heading = std::atan2(-directionX, directionY);
		*(float*)(player + 0x784) = heading;
		*(float*)(player + 0x788) = heading;
		SetLevelVehicleHeading(matrix, directionX, directionY);
	}
	else if ((!grounded && pSpeed_Flag) || playerFlightMovementApplied)
	{
		// Releasing Speed movement stops momentum without another A press.
		SetFlightHorizontalVelocity(player, 0.0f, 0.0f, 0.0f);
	}
	playerFlightMovementApplied = moving;
}

PlayerProcessControl originalPlayerProcessControl = nullptr;

static void __fastcall FlightPlayerProcessControl(uintptr_t entity)
{
	originalPlayerProcessControl(entity);
	FlightStateScope scope;
	// Native control updates standing/tasks first. Set flight velocity afterwards,
	// before world collision, including when a stationary ped skips collision.
	if (!Detach_ImGui.load() && (pFly_Flag || pSpeed_Flag || playerFlightMovementApplied) &&
		entity == Get_Player_Object())
		PlayerFly_Function();
}


ControllerVehicleFlightState controllerVehicleFlight;

static void ResetControllerVehicleFlight()
{
	controllerVehicleFlyActive = false;
	ReleaseFlightGravity(vehicleFlightGravity);
	controllerVehicleFlight = {};
}

static void SetLevelVehicleHeading(uintptr_t matrix, float forwardX, float forwardY)
{
	const float length = std::sqrt(forwardX * forwardX + forwardY * forwardY);
	if (!std::isfinite(length))
		return;
	if (length < 0.0001f)
	{
		// A car pointing vertically has no usable horizontal forward vector.
		forwardX = 0.0f;
		forwardY = 1.0f;
	}
	else
	{
		forwardX /= length;
		forwardY /= length;
	}
	// Verified in CPhysical_ApplyTurnSpeed (SanAndreas.exe+115DE40):
	// matrix +0 = right, +10 = forward, +20 = up; preserve row padding/flags.
	*(float*)(matrix + 0x00) = forwardY;
	*(float*)(matrix + 0x04) = -forwardX;
	*(float*)(matrix + 0x08) = 0.0f;
	*(float*)(matrix + 0x10) = forwardX;
	*(float*)(matrix + 0x14) = forwardY;
	*(float*)(matrix + 0x18) = 0.0f;
	*(float*)(matrix + 0x20) = 0.0f;
	*(float*)(matrix + 0x24) = 0.0f;
	*(float*)(matrix + 0x28) = 1.0f;
}

static bool VehicleHasWheelContact(uintptr_t vehicle)
{
	// CAutomobile vtable and previous suspension compression verified in
	// CAutomobile constructor / ProcessControl, then sampled through CE.
	// Restrict these subclass fields to the verified automobile layout.
	if (*(uintptr_t*)vehicle != moduleBase + 0x4322B78) return false;
	int supportedWheels = 0;
	for (int i = 0; i < 4; ++i)
	{
		const float compression = *(float*)(vehicle + 0xB4C + i * sizeof(float));
		if (std::isfinite(compression) && compression >= -0.25f && compression < 0.999f)
			++supportedWheels;
	}
	return supportedWheels >= 2;
}

static float GetVehicleDescentSpeed(uintptr_t vehicle, uintptr_t matrix, float speed)
{
	// Native CEntity_GetColModel; bounding-box min Z verified against collision code.
	using GetColModel = uintptr_t(__fastcall*)(uintptr_t);
	const uintptr_t colModel = ((GetColModel)(moduleBase + 0x1132900))(vehicle);
	if (!colModel) return speed;
	const float minZ = *(float*)(colModel + 0x08);
	if (!std::isfinite(minZ) || minZ > 0.0f || minZ < -10.0f) return speed;
	const float timeStep = *(float*)(moduleBase + 0x523A2D8);
	if (!std::isfinite(timeStep) || timeStep <= 0.0f) return speed;
	// Brake only within the final few units; allow for wheels below the body.
	const float approach = 1.0f + speed * timeStep * 2.0f;
	float origin[3] = { *(float*)(matrix + 0x30), *(float*)(matrix + 0x34),
		*(float*)(matrix + 0x38) };
	alignas(16) float contact[20] = {};
	uintptr_t hitEntity = 0;
	using VerticalLine = bool(__fastcall*)(const float*, float, void*, uintptr_t*,
		bool, bool, bool, bool, bool, bool, void*);
	// Ignore our own car, restoring the native query state immediately afterwards.
	uintptr_t& ignoredEntity = *(uintptr_t*)(moduleBase + 0x523A8D8);
	const uintptr_t previousIgnored = ignoredEntity;
	ignoredEntity = vehicle;
	const bool hit = ((VerticalLine)(moduleBase + 0x118CFF0))(origin,
		origin[2] + minZ - 0.35f - approach, contact, &hitEntity,
		true, true, false, true, true, false, nullptr);
	ignoredEntity = previousIgnored;
	// Upward-facing surfaces only: a wall must not trigger landing braking.
	if (!hit || !std::isfinite(contact[2]) || contact[6] < 0.5f) return speed;
	const float clearance = origin[2] + minZ - 0.35f - contact[2];
	if (clearance >= approach) return speed;
	const float touchdownSpeed = speed < 0.06f ? speed : 0.06f;
	const float ratio = clearance > 0.0f ? clearance / approach : 0.0f;
	return touchdownSpeed + (speed - touchdownSpeed) * ratio;
}

uintptr_t vehicleSpeedMovementEntity = 0;
bool vehicleSpeedMovementApplied = false;

static void SmoothVehicleStickSteering(uintptr_t matrix, float& x, float& y, float elapsedMs)
{
	constexpr float vehicleTurnResponse = 0.5f; // 50% less angular correction per 8 ms update.
	const float magnitude = std::sqrt(x * x + y * y);
	const float currentX = *(float*)(matrix + 0x10);
	const float currentY = *(float*)(matrix + 0x14);
	if (!std::isfinite(magnitude) || magnitude < 0.0001f ||
		!std::isfinite(currentX) || !std::isfinite(currentY) ||
		currentX * currentX + currentY * currentY < 0.0001f) return;
	const float current = std::atan2(currentY, currentX);
	const float target = std::atan2(y, x);
	const float delta = std::atan2(std::sin(target - current), std::cos(target - current));
	// Scale elapsed time so turn response stays consistent at different frame rates.
	const float response = 1.0f - std::pow(1.0f - vehicleTurnResponse, elapsedMs / 8.0f);
	const float heading = current + delta * response;
	x = std::cos(heading) * magnitude;
	y = std::sin(heading) * magnitude;
}

static void VehicleSpeed_Function()
{
	const uintptr_t vehicle = GetOccupiedPlayerVehicle();
	const uintptr_t matrix = vehicle ? *(uintptr_t*)(vehicle + 0x18) : 0;
	if (!matrix)
	{
		vehicleSpeedMovementEntity = 0;
		vehicleSpeedMovementApplied = false;
		return;
	}
	if (vehicleSpeedMovementEntity != vehicle)
	{
		vehicleSpeedMovementEntity = vehicle;
		vehicleSpeedMovementApplied = false;
	}
	const FlyControllerInput controller = GetFlyControllerInput();
	const bool keyboardForward = FlightKeyDown(VK_LSHIFT);
	const float x = controller.move ? controller.stickX : 0.0f;
	const float y = (keyboardForward ? 1.0f : 0.0f) + (controller.move ? controller.stickY : 0.0f);
	static ULONGLONG lastSteeringUpdate = 0;
	static uintptr_t lastSteeringVehicle = 0;
	const ULONGLONG steeringNow = GetTickCount64();
	const float elapsedMs = (lastSteeringVehicle == vehicle && vehicleSpeedMovementApplied && lastSteeringUpdate)
		? static_cast<float>(steeringNow - lastSteeringUpdate) : 8.0f;
	lastSteeringUpdate = steeringNow;
	lastSteeringVehicle = vehicle;
	const bool moving = vSpeed_Flag && (x != 0.0f || y != 0.0f);
	if (moving)
	{
		float forwardX, forwardY;
		GetFlightCameraHeading(forwardX, forwardY);
		float directionX = forwardX * y + forwardY * x;
		float directionY = forwardY * y - forwardX * x;
		if (controller.move && (controller.stickX != 0.0f || controller.stickY != 0.0f))
			SmoothVehicleStickSteering(matrix, directionX, directionY, elapsedMs);
		SetFlightHorizontalVelocity(vehicle, GetFlightSpeed(vehicleSpeed), directionX, directionY);
		// Horizontal steering belongs to Speed, independently of hover/Fly.
		SetLevelVehicleHeading(matrix, directionX, directionY);
		*(float*)(vehicle + 0x88) = 0.0f;
		*(float*)(vehicle + 0x8C) = 0.0f;
		*(float*)(vehicle + 0x90) = 0.0f;
	}
	else if (vehicleSpeedMovementApplied || (vSpeed_Flag && controllerVehicleFlyActive))
		SetFlightHorizontalVelocity(vehicle, 0.0f, 0.0f, 0.0f);
	vehicleSpeedMovementApplied = moving;
}

static void VehicleFly_Function()
{
	const uintptr_t vehicle = GetOccupiedPlayerVehicle();
	const uintptr_t matrix = vehicle ? *(uintptr_t*)(vehicle + 0x18) : 0;
	if (!matrix)
	{
		ResetControllerVehicleFlight(); // Exited: restore gravity on the old car.
		return;
	}
	const float z = *(float*)(matrix + 0x38);
	if (controllerVehicleFlight.vehicle != vehicle ||
		(controllerVehicleFlight.hovering && vehicleFlightGravity.entity != vehicle))
	{
		ResetControllerVehicleFlight();
		controllerVehicleFlight.vehicle = vehicle;
		controllerVehicleFlight.lastZ = z;
	}
	const FlyControllerInput controller = GetFlyControllerInput();
	const bool up = (FlightKeyDown(VK_SPACE)) || (controller.move && controller.ascend);
	const bool down = (FlightKeyDown(VK_CAPITAL)) || (controller.move && controller.descend);
	bool groundContact = VehicleHasWheelContact(vehicle);
	// Other vehicle types: confirm that native collision stopped descent,
	// rather than treating every wall contact as a landing.
	const bool blockedDown = controllerVehicleFlight.descending &&
		(*(DWORD*)(vehicle + 0x78) & 0x200) &&
		std::fabs(z - controllerVehicleFlight.lastZ) < 0.01f &&
		std::fabs(*(float*)(vehicle + 0x84)) < 0.02f;
	const ULONGLONG now = GetTickCount64();
	if (blockedDown)
	{
		if (!controllerVehicleFlight.descentBlockedSince)
			controllerVehicleFlight.descentBlockedSince = now;
		groundContact |= now - controllerVehicleFlight.descentBlockedSince >= 120;
	}
	else controllerVehicleFlight.descentBlockedSince = 0;
	controllerVehicleFlight.lastZ = z;
	if (down && !up && groundContact)
	{
		controllerVehicleFlight.hovering = false;
		controllerVehicleFlight.landed = true;
		controllerVehicleFlight.descending = false;
		controllerVehicleFlyActive = false;
		ReleaseFlightGravity(vehicleFlightGravity);
		return; // Held D-pad Down cannot repeatedly force a grounded car down.
	}
	if (up)
	{
		controllerVehicleFlight.landed = false;
		controllerVehicleFlight.hovering = true;
	}
	if (controllerVehicleFlight.landed && down && !up)
	{
		controllerVehicleFlyActive = false;
		ReleaseFlightGravity(vehicleFlightGravity);
		return;
	}
	controllerVehicleFlyActive = up || controllerVehicleFlight.hovering ||
		(down && !controllerVehicleFlight.landed);
	if (!controllerVehicleFlyActive)
	{
		ReleaseFlightGravity(vehicleFlightGravity);
		controllerVehicleFlight.descending = false;
		return; // Normal grounded driving when no flight input is held.
	}
	if (!HoldFlightGravity(vehicleFlightGravity, vehicle))
	{
		controllerVehicleFlyActive = false;
		return;
	}
	const float speed = GetFlightSpeed(vehicleSpeed);
	const float directionX = *(float*)(vehicle + 0x7C);
	const float directionY = *(float*)(vehicle + 0x80);
	if (vSpeed_Flag && directionX * directionX + directionY * directionY > 0.0001f)
		SetLevelVehicleHeading(matrix, directionX, directionY);
	else SetLevelVehicleHeading(matrix, *(float*)(matrix + 0x10), *(float*)(matrix + 0x14));
	// Use the selected vertical speed until the ground is close.
	const float downSpeed = down && !up ? GetVehicleDescentSpeed(vehicle, matrix, speed) : speed;
	*(float*)(vehicle + 0x84) = up ? speed : (down ? -downSpeed : 0.0f);
	controllerVehicleFlight.descending = down && !up;
}

bool Flight::CreatePlayerControlHook()
{
	return TRAINER_LOG_STATUS("MH_CreateHook FlightPlayerProcessControl",
		MH_CreateHook((void*)(moduleBase + 0x124EAF0), &FlightPlayerProcessControl,
			reinterpret_cast<void**>(&originalPlayerProcessControl))) == MH_OK;
}

static void DeactivateFlightState()
{
	pSpeed_Flag = pFly_Flag = vSpeed_Flag = vFly_Flag = false;
	const uintptr_t player = Get_Player_Object();
	if (player && playerFlightMovementApplied && playerFlightMovementEntity == player)
		SetFlightHorizontalVelocity(player, 0.0f, 0.0f, 0.0f);
	const uintptr_t vehicle = GetOccupiedPlayerVehicle();
	if (vehicle && vehicleSpeedMovementApplied && vehicleSpeedMovementEntity == vehicle)
		SetFlightHorizontalVelocity(vehicle, 0.0f, 0.0f, 0.0f);
	playerFlightMovementEntity = vehicleSpeedMovementEntity = 0;
	playerFlightMovementApplied = vehicleSpeedMovementApplied = false;
	ReleaseFlightGravity(playerFlightGravity);
	ResetControllerVehicleFlight();
}

void Flight::DeactivateOnGameThread()
{
    FlightStateScope scope;
    DeactivateFlightState();
}

bool Flight::FinishCleanupIfIdle()
{
    if (flightCleanupComplete.load()) return true;
    if (!Detach_ImGui.load() || !TryAcquireSRWLockExclusive(&flightStateLock)) return false;
    // Without applied movement or registered gravity references, there is no
    // engine work to wait for. This also permits unload from a paused menu.
    const bool idle = !playerFlightGravity.entity && !vehicleFlightGravity.entity &&
        !playerFlightMovementApplied && !vehicleSpeedMovementApplied;
    if (idle)
    {
        pSpeed_Flag = pFly_Flag = vSpeed_Flag = vFly_Flag = false;
        controllerVehicleFlyActive = false;
        flightCleanupComplete.store(true);
    }
    ReleaseSRWLockExclusive(&flightStateLock);
    return idle;
}

bool Flight::UpdateOnGameThread()
{
    flightGameThreadId.store(GetCurrentThreadId());
    FlightStateScope scope;
	if (Detach_ImGui)
	{
		if (!flightCleanupComplete.load()) DeactivateFlightState();
		flightCleanupComplete.store(true);
		return false;
	}
	static ULONGLONG lastFlightUpdate = 0;
	const ULONGLONG flightNow = GetTickCount64();
	if (flightNow - lastFlightUpdate >= 8)
	{
		lastFlightUpdate = flightNow;
		if (!pFly_Flag)
		{
			ReleaseFlightGravity(playerFlightGravity);
		}
		VehicleSpeed_Function();
		if (vFly_Flag) VehicleFly_Function();
		else ResetControllerVehicleFlight();
	}
	return true;
}

// Unreal continues pumping its game window while simulation is paused.
// Execute native reference cleanup only on the previously observed game thread.
static UINT FlightCleanupMessage()
{
    static const UINT message = RegisterWindowMessageW(L"Zenbeau.GTA.FlightCleanup");
    return message;
}

void Flight::RequestCleanup(HWND gameWindow)
{
    static ULONGLONG nextRequest = 0;
    const ULONGLONG now = GetTickCount64();
    if (now < nextRequest) return;
    nextRequest = now + 1000;
    const UINT message = FlightCleanupMessage();
    if (message && gameWindow) PostMessageW(gameWindow, message, 0, 0);
}

bool Flight::HandleCleanupMessage(UINT message)
{
    const UINT cleanupMessage = FlightCleanupMessage();
    if (!cleanupMessage || message != cleanupMessage) return false;
    if (Detach_ImGui.load() && GetCurrentThreadId() == flightGameThreadId.load())
    {
        FlightStateScope scope;
        if (!flightCleanupComplete.load()) DeactivateFlightState();
        flightCleanupComplete.store(true);
    }
    return true;
}
