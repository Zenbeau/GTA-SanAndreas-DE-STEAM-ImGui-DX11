#define WIN32_LEAN_AND_MEAN
#include "TrainerLog.h"
#include "TrainerNavigation.h"
#include "../ext/MinHook/MinHook.h"
#if _WIN64 
#pragma comment(lib, "../ext/MinHook/libMinHook.x64.lib")
#else
#pragma comment(lib, "../ext/MinHook/libMinHook.x86.lib")
#endif

#include "../ext/ImGui/imgui.h"
#include "../ext/ImGui/imgui_internal.h"
#include "../ext/ImGui/imgui_impl_win32.h"
#include "../ext/ImGui/imgui_impl_dx11.h"
#include <d3d11.h>
#pragma comment(lib, "d3d11.lib")

#include <iostream>
#include <cmath>
#include <atomic>
#include <vector>
#include <Windows.h>
#include "globals.h"
#include <mmsystem.h>  // for playing sounds
#include "../ext/assets/Font.h"
#include "appearance.h"
#pragma comment(lib, "Winmm.lib")  // for playing sounds

// Globals
HINSTANCE dll_handle;

bool ShowMenu = false; // used to toggle menu
std::atomic<bool> Detach_ImGui{ false };

// boolean checks to avoid 0x8000 hotkeys from spamming
bool insertLast = false;
bool num0Last = false, num1Last = false, num2Last = false, num3Last = false, num4Last = false;
bool num5Last = false, num6Last = false, num7Last = false, num8Last = false, num9Last = false;
bool f6Last = false, f7Last = false;

// Gets "SanAndreas.exe" base module address
HMODULE hModule = GetModuleHandle(NULL);
uintptr_t moduleBase = reinterpret_cast<uintptr_t>(hModule);

// Godmode
bool godmode_Flag = false;
uintptr_t JumpBack0{};

// One Hit Kill
bool ohk_Flag{};
bool DamageMultiplier_Flag{};
uintptr_t JumpBack1{};
uintptr_t JumpBack1_1{};
float Dmg_Val{ 2000.0f };
float Dmg_Multiplier{ 1.0f };
//float negative{ -1.0f };
uintptr_t conditionaljumpB{ moduleBase + 0x119AF84 };

// Infinite Stamina
bool stamina_Flag{ false };
static float staminaValue{};

// Infinite Ammo
bool ammo_Flag{};
uintptr_t JumpBack2{};
uintptr_t conditionaljumpA{ moduleBase + 0x13EE9BD };

// Wanted Level
bool wanted_Flag{};
uintptr_t JumpBack3{};
static DWORD wantedLevel{};
static DWORD chaosLevel{};

// Infinite Vehicle Health
bool vehicleHP_Flag{};
static float vehicleHP{ 1000 };
// Repair Vehicle
bool vehicle_Repair_Flag{};

// Independent horizontal speed and vertical flight controls.
bool pSpeed_Flag = false;
bool pFly_Flag = false;
float playerSpeed{ 0.55f };
bool vSpeed_Flag = false;
bool vFly_Flag = false;
float vehicleSpeed{ 0.60f };

// Vehicle fly rotation hook
bool controllerVehicleFlyActive{};
uintptr_t JumpBack7{};
uintptr_t conditionaljumpC{ moduleBase + 0x115DE61 };

// Teleport to Waypoint
//bool waypoint_Flag{};
uintptr_t waypointBase{};
uintptr_t JumpBack4{};

// Freeze Mission Timer
bool timer1_Flag{};
uintptr_t JumpBack5{};
uintptr_t conditionaljumpD{ moduleBase + 0x1186E69 };

// Change Time of Day
bool time_Flag{};

// Free Mouse Cursor
uintptr_t JumpBack6{};

// Main Thread
uintptr_t JumpBack8{};

// Pickup Coords (Horseshoes, Oysters, rampages etc.)
//bool Pickup_Flag{};
uintptr_t JumpBack9{};
uintptr_t Horseshoe_Coords{};
uintptr_t Oyster_Coords{};
uintptr_t Rampage_Coords{};
uintptr_t moduleAddressA{ moduleBase + 0x53E8BF0 };
//uintptr_t moduleAddressB{ moduleBase + 0x50B0060 };


uintptr_t Get_Player_Object()  // player object only
{
	return *(uintptr_t*)(moduleBase + 0x53EB720);
}

uintptr_t Get_Vehicle_Object()  // vehicle object only
{
	return *(uintptr_t*)(moduleBase + 0x53CFB88);
}

uintptr_t Get_PlayerVehicle_Object()  // player + vehicle shared object
{
	return *(uintptr_t*)(moduleBase + 0x53E26F8);
}

// Function for access rights to a specific memory with specific length ... setting bytes / hook/inject
bool Far_Hook(void* hookAddress, void* functionA, size_t len)
{
	if (len < 14)
	{
		return false;
	}

	DWORD protection;
	TRAINER_LOG_WIN32("VirtualProtect", VirtualProtect(hookAddress, len, PAGE_EXECUTE_READWRITE, &protection));

	memset(hookAddress, 0x00, len);

	*(WORD*)hookAddress = 0x25FF; //Far jump
	*(uintptr_t*)((uintptr_t)hookAddress + 6) = (uintptr_t)(functionA);

	if (len > 14)
	{
		uintptr_t nop_offset = (uintptr_t)hookAddress + 14;

		memset((void*)nop_offset, 0x90, len - 14);
	}

	DWORD temp;
	TRAINER_LOG_WIN32("VirtualProtect", VirtualProtect(hookAddress, len, protection, &temp));

	return true;
}

// Function for restoring bytes back 
void setmemory_back(void* AddressHere, BYTE* value, unsigned int Length)
{
	DWORD Protector;
	TRAINER_LOG_WIN32("VirtualProtect", VirtualProtect(AddressHere, Length, PAGE_EXECUTE_READWRITE, &Protector));

	memcpy(AddressHere, value, Length); // No need to cast value to BYTE*

	DWORD Temporary;
	TRAINER_LOG_WIN32("VirtualProtect", VirtualProtect(AddressHere, Length, Protector, &Temporary));
}

namespace mem
{
	uintptr_t FindAddress(uintptr_t ptr, std::vector<unsigned int> offsets)
	{
		uintptr_t address = ptr;
		for (unsigned int i = 0; i < offsets.size(); ++i)
		{
			address = *(uintptr_t*)address;

			if (address == NULL)
			{
				break;
			}

			address += offsets[i];
		}
		return address;
	}
}

extern HWND window;

struct FlyControllerInput
{
	float stickX = 0.0f;
	float stickY = 0.0f;
	bool move = false;
	bool connected = false;
	bool ascend = false;
	bool descend = false;
};

static FlyControllerInput GetFlyControllerInput()
{
	FlyControllerInput input;
	if (ShowMenu || GetForegroundWindow() != window)
		return input;

	XINPUT_STATE state{};
	if (!TrainerInputCapture::ReadControllerState(state))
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
struct FlightGravityState
{
	uintptr_t entity = 0; // Registered engine reference: cleared on destruction.
	bool originallyEnabled = false;
};

static FlightGravityState playerFlightGravity, vehicleFlightGravity;
static std::atomic<bool> flightCleanupComplete{ false };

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

static float GetFlightSpeed(float speed)
{
	if (GetAsyncKeyState('T') & 0x8000) speed *= 2.0f;
	else if (GetAsyncKeyState('G') & 0x8000) speed *= 0.5f;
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
static uintptr_t playerFlightMovementEntity = 0;
static bool playerFlightMovementApplied = false;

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

void PlayerFly_Function()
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
	const bool keyboardForward = (GetAsyncKeyState(VK_LSHIFT) & 0x8000) != 0;
	const float x = controller.move ? controller.stickX : 0.0f;
	const float y = (keyboardForward ? 1.0f : 0.0f) + (controller.move ? controller.stickY : 0.0f);
	const float directionX = forwardX * y + forwardY * x;
	const float directionY = forwardY * y - forwardX * x;
	const bool moving = pSpeed_Flag && (directionX != 0.0f || directionY != 0.0f);
	const bool up = pFly_Flag && ((GetAsyncKeyState(VK_SPACE) & 0x8000) || controller.ascend);
	const bool down = pFly_Flag && ((GetAsyncKeyState(VK_CAPITAL) & 0x8000) || controller.descend);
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

using PlayerProcessControl = void(__fastcall*)(uintptr_t);
static PlayerProcessControl originalPlayerProcessControl = nullptr;

static void __fastcall FlightPlayerProcessControl(uintptr_t entity)
{
	originalPlayerProcessControl(entity);
	// Native control updates standing/tasks first. Set flight velocity afterwards,
	// before world collision, including when a stationary ped skips collision.
	if (!Detach_ImGui.load() && (pFly_Flag || pSpeed_Flag || playerFlightMovementApplied) &&
		entity == Get_Player_Object())
		PlayerFly_Function();
}

struct ControllerVehicleFlightState
{
	uintptr_t vehicle = 0;
	bool hovering = false;
	bool landed = false;
	bool descending = false;
	float lastZ = 0.0f;
	ULONGLONG descentBlockedSince = 0;
};

static ControllerVehicleFlightState controllerVehicleFlight;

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

static uintptr_t vehicleSpeedMovementEntity = 0;
static bool vehicleSpeedMovementApplied = false;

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
	const bool keyboardForward = (GetAsyncKeyState(VK_LSHIFT) & 0x8000) != 0;
	const float x = controller.move ? controller.stickX : 0.0f;
	const float y = (keyboardForward ? 1.0f : 0.0f) + (controller.move ? controller.stickY : 0.0f);
	const bool moving = vSpeed_Flag && (x != 0.0f || y != 0.0f);
	if (moving)
	{
		float forwardX, forwardY;
		GetFlightCameraHeading(forwardX, forwardY);
		const float directionX = forwardX * y + forwardY * x;
		const float directionY = forwardY * y - forwardX * x;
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

void VehicleFly_Function()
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
	const bool up = (GetAsyncKeyState(VK_SPACE) & 0x8000) || (controller.move && controller.ascend);
	const bool down = (GetAsyncKeyState(VK_CAPITAL) & 0x8000) || (controller.move && controller.descend);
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

float XPos = 0.0f;
float YPos = 0.0f;
float ZPos = 0.0f;
float XPos2 = 0.0f;
float YPos2 = 0.0f;
float ZPos2 = 0.0f;

void SaveLocation()  // Save Location for Teleport
{
	uintptr_t playerObj = Get_PlayerVehicle_Object();
	uintptr_t playerX = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x30 });
	uintptr_t playerY = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x34 });
	uintptr_t playerZ = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x38 });

	if (playerObj)
	{
		// Save Current Location Coordinates
		XPos = *(float*)((uintptr_t)playerX);
		YPos = *(float*)((uintptr_t)playerY);
		ZPos = *(float*)((uintptr_t)playerZ);
	}
}

void LoadLocation()  // Teleport to Saved Location
{
	uintptr_t playerObj = Get_PlayerVehicle_Object();
	uintptr_t playerX = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x30 });
	uintptr_t playerY = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x34 });
	uintptr_t playerZ = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x38 });

	if (playerObj)
	{
		// Save Coordinates for Undo Teleport
		XPos2 = *(float*)((uintptr_t)playerX);
		YPos2 = *(float*)((uintptr_t)playerY);
		ZPos2 = *(float*)((uintptr_t)playerZ);

		if (XPos != 0 && YPos != 0 && ZPos != 0)
		{
			// Load Coordinates to Teleport to Saved Location
			*(float*)((uintptr_t)playerX) = XPos;
			*(float*)((uintptr_t)playerY) = YPos;
			*(float*)((uintptr_t)playerZ) = ZPos;
		}
	}
}

void UndoLocation()
{
	uintptr_t playerObj = Get_PlayerVehicle_Object();
	uintptr_t playerX = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x30 });
	uintptr_t playerY = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x34 });
	uintptr_t playerZ = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x38 });

	if (playerObj && XPos2 != 0 && YPos2 != 0 && ZPos2 != 0)
	{
		*(float*)((uintptr_t)playerX) = XPos2;
		*(float*)((uintptr_t)playerY) = YPos2;
		*(float*)((uintptr_t)playerZ) = ZPos2;
	}
}

void WaypointTeleport()
{
	uintptr_t playerObj = Get_PlayerVehicle_Object();
	uintptr_t playerX = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x30 });
	uintptr_t playerY = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x34 });
	uintptr_t playerZ = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x38 });
	float waypointX = 0.0f;
	float waypointY = 0.0f;
	float waypointZ = 0.0f;
	
	if (waypointBase && playerObj)
	{
		// store waypoint coordinates in variables
		waypointX = *(float*)((uintptr_t)waypointBase + 0x0);
		waypointY = *(float*)((uintptr_t)waypointBase + 0x4);
		waypointZ = *(float*)((uintptr_t)waypointBase + 0x8);

		// teleport to those waypoint coordinates if waypoints aren't pointing to default centre of map (coordinate 0)
		if (waypointX != 0 && waypointY != 0 && waypointZ != 0)
		{
			*(float*)((uintptr_t)playerX) = waypointX;
			*(float*)((uintptr_t)playerY) = waypointY;
			*(float*)((uintptr_t)playerZ) = waypointZ + 10.0f;  // Z Increase (teleport higher so player doesn't fall through ground)
		}
	}
}

void Pickup_Teleport(uintptr_t PickupCoords)
{
	uintptr_t playerX = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x30 });
	uintptr_t playerY = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x34 });
	uintptr_t playerZ = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x38 });
	float pickupX = 0.0f;
	float pickupY = 0.0f;
	float pickupZ = 0.0f;

	if (PickupCoords)
	{
		// store pickup coordinates in variables
		pickupX = *(float*)((uintptr_t)PickupCoords + 0x0);
		pickupY = *(float*)((uintptr_t)PickupCoords + 0x4);
		pickupZ = *(float*)((uintptr_t)PickupCoords + 0x8);

		if (pickupX != 0 && pickupY != 0 && pickupZ != 0)
		{
			*(float*)((uintptr_t)playerX) = pickupX;
			*(float*)((uintptr_t)playerY) = pickupY;
			*(float*)((uintptr_t)playerZ) = pickupZ;
		}
	}
}

uintptr_t time_Base = mem::FindAddress(moduleBase + 0x521C917, { });  // Hours (Clock)

void increase_Time_Of_Day()
{
	BYTE timeIncrement{ 1 };

	if (time_Base)
	{
		BYTE time_Value = *(BYTE*)(time_Base);

		if (time_Value <= 22)
		*(BYTE*)(time_Base) = time_Value + timeIncrement;
	}
}

void decrease_Time_Of_Day()
{
	BYTE timeIncrement{ 1 };

	if (time_Base)
	{
		BYTE time_Value = *(BYTE*)(time_Base);

		if (time_Value >= 1)
		*(BYTE*)(time_Base) = time_Value - timeIncrement;
	}
}

// Wanted Level
typedef void(__fastcall* _Wanted_Level)(uintptr_t wanted_Obj, int stars);
_Wanted_Level Wanted_Level;

void Set_Wanted(int stars_var)
{
	uintptr_t wanted_Object = mem::FindAddress(moduleBase + 0x53EB728, {});  // Wanted Object
	Wanted_Level(*(uintptr_t*)wanted_Object, stars_var);
}

// Fix Vehicles (fixes cosmetic damage. to restore health you have to set vehicle health offset 0x79C to 1000.0f)
typedef void(__thiscall* _Fix_Vehicle)(uintptr_t vehicle);
_Fix_Vehicle Fix_Vehicle;

void Repair_Vehicle()
{
	uintptr_t vehicleBase = *reinterpret_cast<uintptr_t*>(moduleBase + 0x53CFB88);
	if (vehicleBase)
	{
		uintptr_t vehClass = *reinterpret_cast<uintptr_t*>(vehicleBase + 0x0);

		if (vehClass == moduleBase + 0x04322B78) // cars
		{
			*(float*)(vehicleBase + 0x79C) = 1000.0f;
			Fix_Vehicle(vehicleBase);
		}
		else if (vehClass == moduleBase + 0x04324D78) // helicopters
		{
			*(float*)(vehicleBase + 0x79C) = 1000.0f;
		}
		else if (vehClass == moduleBase + 0x04325278) // planes
		{
			*(float*)(vehicleBase + 0x79C) = 1000.0f;
		}
		else if (vehClass == moduleBase + 0x04323E60) // bikes
		{
			*(float*)(vehicleBase + 0x79C) = 1000.0f;
			*(bool*)(vehicleBase + 0x974) = 0;
			*(bool*)(vehicleBase + 0x975) = 0;
		}
		else if (vehClass == moduleBase + 0x04323C00) // bicycles
		{
			*(float*)(vehicleBase + 0x79C) = 1000.0f;
		}
		else if (vehClass == moduleBase + 0x043239A8) // boats
		{
			*(float*)(vehicleBase + 0x79C) = 1000.0f;
		}
	}
}

// Vehicle Color Changer
typedef void(__fastcall* _Color_Changer)(uintptr_t cObj);
_Color_Changer Color_Changer;

void Change_VehicleColor(int selectedItem)
{
	uintptr_t vehicleBase_Ptr = mem::FindAddress(moduleBase + 0x53CFB88, { });

	if (vehicleBase_Ptr)
	{
		uintptr_t vehicleBase = *(uintptr_t*)(vehicleBase_Ptr);

		switch (selectedItem)
		{
			case 0:	// Purple
			{
				*(BYTE*)(vehicleBase + 0x67C) = 5;
				*(BYTE*)(vehicleBase + 0x67D) = 5;
				*(BYTE*)(vehicleBase + 0x67E) = 5;
				*(BYTE*)(vehicleBase + 0x67F) = 5;
				Color_Changer(vehicleBase);
				break;
			}
			case 1:	// Green
			{
				*(BYTE*)(vehicleBase + 0x67C) = 16;
				*(BYTE*)(vehicleBase + 0x67D) = 16;
				*(BYTE*)(vehicleBase + 0x67E) = 16;
				*(BYTE*)(vehicleBase + 0x67F) = 16;
				Color_Changer(vehicleBase);
				break;
			}
			case 2:	// Grove Green
			{
				*(BYTE*)(vehicleBase + 0x67C) = 44;
				*(BYTE*)(vehicleBase + 0x67D) = 44;
				*(BYTE*)(vehicleBase + 0x67E) = 44;
				*(BYTE*)(vehicleBase + 0x67F) = 44;
				Color_Changer(vehicleBase);
				break;
			}
			case 3: // Yellow
			{
				*(BYTE*)(vehicleBase + 0x67C) = 6;
				*(BYTE*)(vehicleBase + 0x67D) = 6;
				*(BYTE*)(vehicleBase + 0x67E) = 6;
				*(BYTE*)(vehicleBase + 0x67F) = 6;
				Color_Changer(vehicleBase);
				break;
			}
			case 4:	// Pink
			{
				*(BYTE*)(vehicleBase + 0x67C) = 126;
				*(BYTE*)(vehicleBase + 0x67D) = 126;
				*(BYTE*)(vehicleBase + 0x67E) = 126;
				*(BYTE*)(vehicleBase + 0x67F) = 126;
				Color_Changer(vehicleBase);
				break;
			}
			case 5:	// Cherry Red
			{
				*(BYTE*)(vehicleBase + 0x67C) = 3;
				*(BYTE*)(vehicleBase + 0x67D) = 3;
				*(BYTE*)(vehicleBase + 0x67E) = 3;
				*(BYTE*)(vehicleBase + 0x67F) = 3;
				Color_Changer(vehicleBase);
				break;
			}
			case 6:	// Torino Red
			{
				*(BYTE*)(vehicleBase + 0x67C) = 18;
				*(BYTE*)(vehicleBase + 0x67D) = 18;
				*(BYTE*)(vehicleBase + 0x67E) = 18;
				*(BYTE*)(vehicleBase + 0x67F) = 18;
				Color_Changer(vehicleBase);
				break;
			}
			case 7:	// Elec.CurrantRed
			{
				*(BYTE*)(vehicleBase + 0x67C) = 70;
				*(BYTE*)(vehicleBase + 0x67D) = 70;
				*(BYTE*)(vehicleBase + 0x67E) = 70;
				*(BYTE*)(vehicleBase + 0x67F) = 70;
				Color_Changer(vehicleBase);
				break;
			}
			case 8:	// Blue
			{
				*(BYTE*)(vehicleBase + 0x67C) = 2;
				*(BYTE*)(vehicleBase + 0x67D) = 2;
				*(BYTE*)(vehicleBase + 0x67E) = 2;
				*(BYTE*)(vehicleBase + 0x67F) = 2;
				Color_Changer(vehicleBase);
				break;
			}
			case 9: // Bright Blue
			{
				*(BYTE*)(vehicleBase + 0x67C) = 7;
				*(BYTE*)(vehicleBase + 0x67D) = 7;
				*(BYTE*)(vehicleBase + 0x67E) = 7;
				*(BYTE*)(vehicleBase + 0x67F) = 7;
				Color_Changer(vehicleBase);
				break;
			}
			case 10: // Light Blue
			{
				*(BYTE*)(vehicleBase + 0x67C) = 32;
				*(BYTE*)(vehicleBase + 0x67D) = 32;
				*(BYTE*)(vehicleBase + 0x67E) = 32;
				*(BYTE*)(vehicleBase + 0x67F) = 32;
				Color_Changer(vehicleBase);
				break;
			}
			case 11: // Ultra Blue
			{
				*(BYTE*)(vehicleBase + 0x67C) = 79;
				*(BYTE*)(vehicleBase + 0x67D) = 79;
				*(BYTE*)(vehicleBase + 0x67E) = 79;
				*(BYTE*)(vehicleBase + 0x67F) = 79;
				Color_Changer(vehicleBase);
				break;
			}
			case 12: // Petrol Blue
			{
				*(BYTE*)(vehicleBase + 0x67C) = 53;
				*(BYTE*)(vehicleBase + 0x67D) = 53;
				*(BYTE*)(vehicleBase + 0x67E) = 53;
				*(BYTE*)(vehicleBase + 0x67F) = 53;
				Color_Changer(vehicleBase);
				break;
			}
			case 13: // Arctic Pearl
			{
				*(BYTE*)(vehicleBase + 0x67C) = 93;
				*(BYTE*)(vehicleBase + 0x67D) = 93;
				*(BYTE*)(vehicleBase + 0x67E) = 93;
				*(BYTE*)(vehicleBase + 0x67F) = 93;
				Color_Changer(vehicleBase);
				break;
			}
			case 14: // Malachite
			{
				*(BYTE*)(vehicleBase + 0x67C) = 98;
				*(BYTE*)(vehicleBase + 0x67D) = 98;
				*(BYTE*)(vehicleBase + 0x67E) = 98;
				*(BYTE*)(vehicleBase + 0x67F) = 98;
				Color_Changer(vehicleBase);
				break;
			}
			case 15: // Gray
			{
				*(BYTE*)(vehicleBase + 0x67C) = 13;
				*(BYTE*)(vehicleBase + 0x67D) = 13;
				*(BYTE*)(vehicleBase + 0x67E) = 13;
				*(BYTE*)(vehicleBase + 0x67F) = 13;
				Color_Changer(vehicleBase);
				break;
			}
			case 16: // Black
			{
				*(BYTE*)(vehicleBase + 0x67C) = 0;
				*(BYTE*)(vehicleBase + 0x67D) = 0;
				*(BYTE*)(vehicleBase + 0x67E) = 0;
				*(BYTE*)(vehicleBase + 0x67F) = 0;
				Color_Changer(vehicleBase);
				break;
			}
			case 17: // White
			{
				*(BYTE*)(vehicleBase + 0x67C) = 1;
				*(BYTE*)(vehicleBase + 0x67D) = 1;
				*(BYTE*)(vehicleBase + 0x67E) = 1;
				*(BYTE*)(vehicleBase + 0x67F) = 1;
				Color_Changer(vehicleBase);
				break;
			}
		}
	}
}

struct unknownStruct
{
	unsigned long field1_ = 0x34EE26;
	unsigned long field2_ = 0;
	unsigned char field3_ = 2;
	unsigned char field4_ = 0;
	unsigned char field5_ = 0;
	unsigned char field6_ = 0;
	unsigned long field7_ = 0xFFFFFFFF;
};

// Vehicle Material Color Changer
typedef void(__fastcall* _Material_Color_Changer)(uintptr_t material, const unknownStruct& a2, const ImVec4& rgba);
_Material_Color_Changer Material_Color_Changer;

enum VEHICLES {
	LANDSTALKER = 400,
	BRAVURA,
	BUFFALO,
	LINERUNNER,
	PERENNIAL,
	SENTINEL,
	DUMPER,
	FIRE_TRUCK,
	TRASHMASTER,
	STRETCH,
	MANANA,
	INFERNUS,
	VOODOO,
	PONY,
	MULE,
	CHEETAH,
	AMBULANCE,
	LEVIATHAN,
	MOONBEAM,
	ESPERANTO,
	TAXI,
	WASHINGTON,
	BOBCAT,
	MR_WHOOPEE,
	BF_INJECTION,
	HUNTER,
	PREMIER,
	ENFORCER,
	SECURICAR,
	BANSHEE,
	PREDATOR,
	BUS,
	RHINO,
	BARRACKS,
	HOTKNIFE,
	TRAILER_1,
	PREVION,
	COACH,
	CABBIE,
	STALLION,
	RUMPO,
	RC_BANDIT,
	ROMERO,
	PACKER,
	MONSTER,
	ADMIRAL,
	SQUALO,
	SEASPARROW,
	PIZZABOY,
	TRAM,
	TRAILER_2,
	TURISMO,
	SPEEDER,
	REEFER,
	TROPIC,
	FLATBED,
	YANKEE,
	CADDY,
	SOLAIR,
	BERKLEYS_RC_VAN,
	SKIMMER,
	PCJ_600,
	FAGGIO,
	FREEWAY,
	RC_BARON,
	RC_RAIDER,
	GLENDALE,
	OCEANIC,
	SANCHEZ,
	SPARROW,
	PATRIOT,
	QUADBIKE,
	COASTGUARD,
	DINGHY,
	HERMES,
	SABRE,
	RUSTLER,
	ZR_350,
	WALTON,
	REGINA,
	COMET,
	BMX,
	BURRITO,
	CAMPER,
	MARQUIS,
	BAGGAGE,
	DOZER,
	MAVERICK,
	NEWS_CHOPPER,
	RANCHER,
	FBI_RANCHER,
	VIRGO,
	GREENWOOD,
	JETMAX,
	HOTRING_RACER,
	SANDKING,
	BLISTA_COMPACT,
	POLICE_MAVERICK,
	BOXVILLE,
	BENSON,
	MESA,
	RC_GOBLIN,
	HOTRING_RACER_2,
	HOTRING_RACER_3,
	BLOODRING_BANGER,
	RANCHER_LURE,
	SUPER_GT,
	ELEGANT,
	JOURNEY,
	BIKE_1,
	MOUNTAIN_BIKE,
	BEAGLE,
	CROPDUSTER,
	STUNTPLANE,
	TANKER,
	ROADTRAIN,
	NEBULA,
	MAJESTIC,
	BUCCANEER,
	SHAMAL,
	HYDRA,
	FCR_900,
	NRG_500,
	HPV_1000,
	CEMENT_TRUCK,
	TOWTRUCK,
	FORTUNE,
	CADRONA,
	FBI_TRUCK,
	WILLARD,
	FORKLIFT,
	TRACTOR,
	COMBINE_HARVESTER,
	FELTZER,
	REMINGTON,
	SLAMVAN,
	BLADE,
	FREIGHT,
	BROWN_STREAK,
	VORTEX,
	VINCENT,
	BULLET,
	CLOVER,
	SADLER,
	FIRE_TRUCK_LADDER,
	HUSTLER,
	INTRUDER,
	PRIMO,
	CARGOBOB,
	TAMPA,
	SUNRISE,
	MERIT,
	UTILITY_VAN,
	NEVADA,
	YOSEMITE,
	WINDSOR,
	MONSTER_2,
	MONSTER_3,
	URANUS,
	JESTER,
	SULTAN,
	STRATUM,
	ELEGY,
	RAINDANCE,
	RC_TIGER,
	FLASH,
	TAHOMA,
	SAVANNA,
	BANDITO,
	FREIGHT_TRAIN_FLATBED,
	STREAK_TRAIN_TRAILER,
	KART,
	MOWER,
	DUNE,
	SWEEPER,
	BROADWAY,
	TORNADO,
	AT_400,
	DFT_30,
	HUNTLEY,
	STAFFORD,
	BF_400,
	NEWSVAN,
	TUG,
	TRAILER_TANKER_COMMANDO,
	EMPEROR,
	WAYFARER,
	EUROS,
	HOTDOG,
	CLUB,
	BOX_FREIGHT,
	TRAILER_3,
	ANDROMADA,
	DODO,
	RC_CAM,
	LAUNCH,
	POLICE_LS,
	POLICE_SF,
	POLICE_LV,
	POLICE_RANGER,
	PICADOR,
	SWAT,
	ALPHA,
	PHOENIX,
	GLENDALE_DAMAGED,
	SADLER_DAMAGED,
	BAGGAGE_TRAILER_COVERED,
	BAGGAGE_TRAILER_UNCOVERED,
	TRAILER_STAIRS,
	BOXVILLE_MISSION,
	FARM_TRAILER,
	STREET_CLEAN_TRAILER
};

//static int vehicleEnumMap[] = {
//	VEHICLES::LANDSTALKER, VEHICLES::BRAVURA, VEHICLES::BUFFALO, VEHICLES::LINERUNNER, VEHICLES::PERENNIAL, VEHICLES::SENTINEL,
//	VEHICLES::DUMPER, VEHICLES::FIRE_TRUCK, VEHICLES::TRASHMASTER, VEHICLES::STRETCH, VEHICLES::MANANA, VEHICLES::INFERNUS,
//	VEHICLES::VOODOO, VEHICLES::PONY, VEHICLES::MULE, VEHICLES::CHEETAH, VEHICLES::AMBULANCE, VEHICLES::LEVIATHAN,
//	VEHICLES::MOONBEAM, VEHICLES::ESPERANTO, VEHICLES::TAXI, VEHICLES::WASHINGTON, VEHICLES::BOBCAT, VEHICLES::MR_WHOOPEE,
//	VEHICLES::BF_INJECTION, VEHICLES::HUNTER, VEHICLES::PREMIER, VEHICLES::ENFORCER, VEHICLES::SECURICAR, VEHICLES::BANSHEE,
//	VEHICLES::PREDATOR, VEHICLES::BUS, VEHICLES::RHINO, VEHICLES::BARRACKS, VEHICLES::HOTKNIFE, VEHICLES::TRAILER_1,
//	VEHICLES::PREVION, VEHICLES::COACH, VEHICLES::CABBIE, VEHICLES::STALLION, VEHICLES::RUMPO, VEHICLES::RC_BANDIT,
//	VEHICLES::ROMERO, VEHICLES::PACKER, VEHICLES::MONSTER, VEHICLES::ADMIRAL, VEHICLES::SQUALO, VEHICLES::SEASPARROW,
//	VEHICLES::PIZZABOY, VEHICLES::TRAM, VEHICLES::TRAILER_2, VEHICLES::TURISMO, VEHICLES::SPEEDER, VEHICLES::REEFER,
//	VEHICLES::TROPIC, VEHICLES::FLATBED, VEHICLES::YANKEE, VEHICLES::CADDY, VEHICLES::SOLAIR, VEHICLES::BERKLEYS_RC_VAN,
//	VEHICLES::SKIMMER, VEHICLES::PCJ_600, VEHICLES::FAGGIO, VEHICLES::FREEWAY, VEHICLES::RC_BARON, VEHICLES::RC_RAIDER,
//	VEHICLES::GLENDALE, VEHICLES::OCEANIC, VEHICLES::SANCHEZ, VEHICLES::SPARROW, VEHICLES::PATRIOT, VEHICLES::QUADBIKE,
//	VEHICLES::COASTGUARD, VEHICLES::DINGHY, VEHICLES::HERMES, VEHICLES::SABRE, VEHICLES::RUSTLER, VEHICLES::ZR_350,
//	VEHICLES::WALTON, VEHICLES::REGINA, VEHICLES::COMET, VEHICLES::BMX, VEHICLES::BURRITO, VEHICLES::CAMPER,
//	VEHICLES::MARQUIS, VEHICLES::BAGGAGE, VEHICLES::DOZER, VEHICLES::MAVERICK, VEHICLES::NEWS_CHOPPER, VEHICLES::RANCHER,
//	VEHICLES::FBI_RANCHER, VEHICLES::VIRGO, VEHICLES::GREENWOOD, VEHICLES::JETMAX, VEHICLES::HOTRING_RACER,
//	VEHICLES::SANDKING, VEHICLES::BLISTA_COMPACT, VEHICLES::POLICE_MAVERICK, VEHICLES::BOXVILLE, VEHICLES::BENSON,
//	VEHICLES::MESA, VEHICLES::RC_GOBLIN, VEHICLES::HOTRING_RACER_2, VEHICLES::HOTRING_RACER_3, VEHICLES::BLOODRING_BANGER,
//	VEHICLES::RANCHER_LURE, VEHICLES::SUPER_GT, VEHICLES::ELEGANT, VEHICLES::JOURNEY, VEHICLES::BIKE_1, VEHICLES::MOUNTAIN_BIKE,
//	VEHICLES::BEAGLE, VEHICLES::CROPDUSTER, VEHICLES::STUNTPLANE, VEHICLES::TANKER, VEHICLES::ROADTRAIN, VEHICLES::NEBULA,
//	VEHICLES::MAJESTIC, VEHICLES::BUCCANEER, VEHICLES::SHAMAL, VEHICLES::HYDRA, VEHICLES::FCR_900, VEHICLES::NRG_500,
//	VEHICLES::HPV_1000, VEHICLES::CEMENT_TRUCK, VEHICLES::TOWTRUCK, VEHICLES::FORTUNE, VEHICLES::CADRONA, VEHICLES::FBI_TRUCK,
//	VEHICLES::WILLARD, VEHICLES::FORKLIFT, VEHICLES::TRACTOR, VEHICLES::COMBINE_HARVESTER, VEHICLES::FELTZER, VEHICLES::REMINGTON,
//	VEHICLES::SLAMVAN, VEHICLES::BLADE, VEHICLES::FREIGHT, VEHICLES::BROWN_STREAK, VEHICLES::VORTEX, VEHICLES::VINCENT,
//	VEHICLES::BULLET, VEHICLES::CLOVER, VEHICLES::SADLER, VEHICLES::FIRE_TRUCK_LADDER, VEHICLES::HUSTLER, VEHICLES::INTRUDER,
//	VEHICLES::PRIMO, VEHICLES::CARGOBOB, VEHICLES::TAMPA, VEHICLES::SUNRISE, VEHICLES::MERIT, VEHICLES::UTILITY_VAN,
//	VEHICLES::NEVADA, VEHICLES::YOSEMITE, VEHICLES::WINDSOR, VEHICLES::MONSTER_2, VEHICLES::MONSTER_3, VEHICLES::URANUS,
//	VEHICLES::JESTER, VEHICLES::SULTAN, VEHICLES::STRATUM, VEHICLES::ELEGY, VEHICLES::RAINDANCE, VEHICLES::RC_TIGER,
//	VEHICLES::FLASH, VEHICLES::TAHOMA, VEHICLES::SAVANNA, VEHICLES::BANDITO, VEHICLES::FREIGHT_TRAIN_FLATBED,
//	VEHICLES::STREAK_TRAIN_TRAILER, VEHICLES::KART, VEHICLES::MOWER, VEHICLES::DUNE, VEHICLES::SWEEPER, VEHICLES::BROADWAY,
//	VEHICLES::TORNADO, VEHICLES::AT_400, VEHICLES::DFT_30, VEHICLES::HUNTLEY, VEHICLES::STAFFORD, VEHICLES::BF_400,
//	VEHICLES::NEWSVAN, VEHICLES::TUG, VEHICLES::TRAILER_TANKER_COMMANDO, VEHICLES::EMPEROR, VEHICLES::WAYFARER, VEHICLES::EUROS,
//	VEHICLES::HOTDOG, VEHICLES::CLUB, VEHICLES::BOX_FREIGHT, VEHICLES::TRAILER_3, VEHICLES::ANDROMADA, VEHICLES::DODO,
//	VEHICLES::RC_CAM, VEHICLES::LAUNCH, VEHICLES::POLICE_LS, VEHICLES::POLICE_SF, VEHICLES::POLICE_LV, VEHICLES::POLICE_RANGER,
//	VEHICLES::PICADOR, VEHICLES::SWAT, VEHICLES::ALPHA, VEHICLES::PHOENIX, VEHICLES::GLENDALE_DAMAGED, VEHICLES::SADLER_DAMAGED,
//	VEHICLES::BAGGAGE_TRAILER_COVERED, VEHICLES::BAGGAGE_TRAILER_UNCOVERED, VEHICLES::TRAILER_STAIRS, VEHICLES::BOXVILLE_MISSION,
//	VEHICLES::FARM_TRAILER, VEHICLES::STREET_CLEAN_TRAILER
//};


// Request Model
typedef void(__fastcall* _Request_Model)(int modelID, int a2, int a3);
_Request_Model Request_Model;
// Get Resource Pointer
//typedef uintptr_t(__thiscall* _Resource_Ptr)(uintptr_t a1);
//_Resource_Ptr Resource_Ptr;
// Load Requested Model
//typedef void(__fastcall* _Load_Requested_Model)(uintptr_t a1, bool a2);
//_Load_Requested_Model Load_Requested_Model;
// Load All Models Now
typedef void(__fastcall* _Load_Model_Now)();
_Load_Model_Now Load_Model_Now;
// Mark Model As No Longer Needed
typedef void(__fastcall* _Destroy_Model)(int modelID);
_Destroy_Model Destroy_Model;

// call vehicle spawn functions //
// Get vehicle pointer
typedef uintptr_t(__fastcall* _Get_Vehicle_Pointer)();
_Get_Vehicle_Pointer Get_Vehicle_Pointer;
// Init_Vehicle_Model
typedef void(__thiscall* _Init_Vehicle_Model)(uintptr_t veh);
_Init_Vehicle_Model Init_Vehicle_Model;
// Vehicle Model Stuff
typedef void(__thiscall* _Vehicle_Model_Stuff)(uintptr_t veh_model);
_Vehicle_Model_Stuff Vehicle_Model_Stuff;
// Vehicle Model Stuff 2
typedef void(__fastcall* _Vehicle_Model_Stuff2)(uintptr_t veh_model);
_Vehicle_Model_Stuff2 Vehicle_Model_Stuff2;
// Vehicle Model Stuff 3
typedef void(__fastcall* _Vehicle_Model_Stuff3)(short veh_model);
_Vehicle_Model_Stuff3 Vehicle_Model_Stuff3;
// Init Vehicle Physics
typedef void(__fastcall* _Init_Vehicle_Physics)(uintptr_t veh);
_Init_Vehicle_Physics Init_Vehicle_Physics;
// Vehicle Stuff
typedef void(__fastcall* _Vehicle_Stuff)(uintptr_t veh);
_Vehicle_Stuff Vehicle_Stuff;
// Vehicle Stuff 2
typedef void(__fastcall* _Vehicle_Stuff2)(uintptr_t veh);
_Vehicle_Stuff2 Vehicle_Stuff2;
// Vehicle Stuff 3
typedef void(__fastcall* _Vehicle_Stuff3)(uintptr_t veh, float a1, float a2, float a3);
_Vehicle_Stuff3 Vehicle_Stuff3;
// Vehicle Stuff 4
//typedef void(__fastcall* _Vehicle_Stuff4)(uintptr_t veh, uintptr_t a2);
//_Vehicle_Stuff4 Vehicle_Stuff4;
	
// Init CVehicle
typedef uintptr_t(__fastcall* _Init_CVehicle)(uintptr_t vehpointer, VEHICLES modelID, BYTE a3, BYTE a4);  // a3 and a4 by default are 1
_Init_CVehicle Init_CVehicle;

// Init CBigVehicle
typedef uintptr_t(__fastcall* _Init_CBigVehicle)(uintptr_t vehpointer, VEHICLES modelID, BYTE a3);  // a3 by default is 1
_Init_CBigVehicle Init_CBigVehicle;

// Init CQuadBike
typedef uintptr_t(__fastcall* _Init_CQuadBike)(uintptr_t vehpointer, VEHICLES modelID, BYTE a3);  // a3 by default is 1
_Init_CQuadBike Init_CQuadBike;

// Init CHelicopter
typedef uintptr_t(__fastcall* _Init_CHelicopter)(uintptr_t vehpointer, VEHICLES modelID, BYTE a3);  // a3 by default is 1
_Init_CHelicopter Init_CHelicopter;

// Init CPlane
typedef uintptr_t(__fastcall* _Init_CPlane)(uintptr_t vehpointer, VEHICLES modelID, BYTE a3);  // a3 by default is 1
_Init_CPlane Init_CPlane;

// Init CBoat
typedef uintptr_t(__fastcall* _Init_CBoat)(uintptr_t vehpointer, VEHICLES modelID, BYTE a3);  // a3 by default is 1
_Init_CBoat Init_CBoat;

// Init CBike
typedef uintptr_t(__fastcall* _Init_CBike)(uintptr_t vehpointer, VEHICLES modelID, BYTE a3);  // a3 by default is 1
_Init_CBike Init_CBike;

// Init CBicycle
typedef uintptr_t(__fastcall* _Init_CBicycle)(uintptr_t vehpointer, VEHICLES modelID, BYTE a3);  // a3 by default is 1
_Init_CBicycle Init_CBicycle;

// Init CTrailer
typedef uintptr_t(__fastcall* _Init_CTrailer)(uintptr_t vehpointer, VEHICLES modelID, BYTE a3);  // a3 by default is 1
_Init_CTrailer Init_CTrailer;
	
enum VEHICLE_TYPE
{
	MOBILE_VEHICLE,
	BIG_VEHICLE = 1,
	QUAD_BIKE = 2,
	HELICOPTER = 3,
	PLANE = 4,
	BOAT = 5,
	//TRAIN = 6,
	BIKE = 9,
	BICYCLE = 10,  // 0xA
	TRAILER = 11,  // 0xB
};

class Vector3
{
public:
	float X, Y, Z;

	Vector3(float x, float y, float z)
	{
		X = x;
		Y = y;
		Z = z;
	}
};

//bool Can_Spawn_Vehicle()
//{
//	int counter = 0;
//	uintptr_t vehPool = *(uintptr_t*)(moduleBase + 0x531D410);
//	uintptr_t vehExists = *(uintptr_t*)(vehPool + 0x8);
//	int poolsize = *(int*)(vehPool + 0x10);
//
//	for (int i = 0; i < poolsize; ++i)
//	{
//		if ((*(BYTE*)(vehExists + i) & 0x80) == 0)
//			counter++;
//	}
//
//	// If all slots are occupied, return false
//	if (counter >= poolsize)
//		return false;
//
//	return true;
//}

void Create_Vehicle(VEHICLES vehicle)
{
	uintptr_t XVec_Ptr = mem::FindAddress(moduleBase + 0x50695B0, { });
	uintptr_t YVec_Ptr = mem::FindAddress(moduleBase + 0x50695B4, { });
	uintptr_t player = Get_Player_Object();

	if (player && XVec_Ptr && YVec_Ptr)
	{
		float Cam_XVec = *(float*)XVec_Ptr;
		float Cam_YVec = *(float*)YVec_Ptr;

		uintptr_t player_matrix = *(uintptr_t*)((uintptr_t)player + 0x18);
		Vector3 playerPos = *(Vector3*)((uintptr_t)player_matrix + 0x30);
				
		//uintptr_t re_ptr = *reinterpret_cast<uintptr_t*>(moduleBase + 0x53A0EA8);

		Request_Model(vehicle, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		
		uintptr_t vehicle_info = *(uintptr_t*)(moduleBase + static_cast<long long>(vehicle) * 8 + 0x05242FE0);
		if (vehicle_info)
		{
			VEHICLE_TYPE vehtype = *(VEHICLE_TYPE*)((uintptr_t)vehicle_info + 0x84);
			
			switch (vehtype)
			{
				case MOBILE_VEHICLE:
				{
					if (uintptr_t veh = Get_Vehicle_Pointer())
					{
						if (Init_CVehicle(veh, vehicle, 1, 1))
						{
							Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));

							uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;

							/*Update_CVehicle_Transform(veh + 0x8, 0, 0, 3.49f);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/

							/*uintptr_t vehclass = *(uintptr_t*)(veh);

							Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
							Init_Vehicle_Model(veh);*/

							float facing = *(float*)((uintptr_t)player + 0x784);
							Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);

							*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
							*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
							*(int*)((uintptr_t)veh + 0x7EC) = 1;
							
							uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
							//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

							Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
							Vehicle_Model_Stuff(veh);
							Vehicle_Model_Stuff2(veh);
							//Init_Vehicle_Physics(veh);

							int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

							if (vehtype2 == 9)
							{
								Vehicle_Stuff(veh);
							}
							else if (vehtype2 != 5)
							{
								Vehicle_Stuff2(veh);
							}
						}
					}
				}
				break;
				case BIG_VEHICLE:
				{
					if (uintptr_t veh = Get_Vehicle_Pointer())
					{
						if (Init_CBigVehicle(veh, vehicle, 1))
						{
							Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));

							uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;

							/*Update_CVehicle_Transform(veh + 0x8, 0, 0, 3.49f);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/

							/*uintptr_t vehclass = *(uintptr_t*)(veh);

							Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
							Init_Vehicle_Model(veh);*/

							float facing = *(float*)((uintptr_t)player + 0x784);
							Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);

							*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
							*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
							*(int*)((uintptr_t)veh + 0x7EC) = 1;

							uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
							//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

							Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
							Vehicle_Model_Stuff(veh);
							Vehicle_Model_Stuff2(veh);
							//Init_Vehicle_Physics(veh);

							int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

							if (vehtype2 == 9)
							{
								Vehicle_Stuff(veh);
							}
							else if (vehtype2 != 5)
							{
								Vehicle_Stuff2(veh);
							}
						}
					}
				}
				break;
				case QUAD_BIKE:
				{
					if (uintptr_t veh = Get_Vehicle_Pointer())
					{
						if (Init_CQuadBike(veh, vehicle, 1))
						{
							Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));

							uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;

							/*Update_CVehicle_Transform(veh + 0x8, 0, 0, 3.49f);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/

							/*uintptr_t vehclass = *(uintptr_t*)(veh);

							Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
							Init_Vehicle_Model(veh);*/

							float facing = *(float*)((uintptr_t)player + 0x784);
							Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);

							*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
							*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
							*(int*)((uintptr_t)veh + 0x7EC) = 1;

							uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
							//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

							Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
							Vehicle_Model_Stuff(veh);
							Vehicle_Model_Stuff2(veh);
							//Init_Vehicle_Physics(veh);

							int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

							if (vehtype2 == 9)
							{
								Vehicle_Stuff(veh);
							}
							else if (vehtype2 != 5)
							{
								Vehicle_Stuff2(veh);
							}
						}
					}
				}
				break;
				case HELICOPTER:
				{
					if (uintptr_t veh = Get_Vehicle_Pointer())
					{
						if (Init_CHelicopter(veh, vehicle, 1))
						{
							Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));
								
							uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;

							/*Update_CVehicle_Transform(veh + 0x8, 0, 0, 3.49f);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/
								
							/*uintptr_t vehclass = *(uintptr_t*)(veh);

							Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
							Init_Vehicle_Model(veh);*/

							float facing = *(float*)((uintptr_t)player + 0x784);
							Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);

							*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
							*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
							*(int*)((uintptr_t)veh + 0x7EC) = 1;
							
							uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
							//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

							Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
							Vehicle_Model_Stuff(veh);
							Vehicle_Model_Stuff2(veh);
							//Init_Vehicle_Physics(veh);

							int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

							if (vehtype2 == 9)
							{
								Vehicle_Stuff(veh);
							}
							else if (vehtype2 != 5)
							{
								Vehicle_Stuff2(veh);
							}
						}
					}
				}
				break;
				case PLANE:
				{
					if (uintptr_t veh = Get_Vehicle_Pointer())
					{
						if (Init_CPlane(veh, vehicle, 1))
						{
							Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));
								
							uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;
														
							/*Update_CVehicle_Transform(veh + 0x8, 0, 0, 3.49f);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/

							/*uintptr_t vehclass = *(uintptr_t*)(veh);

							Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
							Init_Vehicle_Model(veh);*/

							float facing = *(float*)((uintptr_t)player + 0x784);
							Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);
							
							*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
							*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
							*(int*)((uintptr_t)veh + 0x7EC) = 1;
							
							uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
							//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

							Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
							Vehicle_Model_Stuff(veh);
							Vehicle_Model_Stuff2(veh);
							//Init_Vehicle_Physics(veh);

							int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

							if (vehtype2 == 9)
							{
								Vehicle_Stuff(veh);
							}
							else if (vehtype2 != 5)
							{
								Vehicle_Stuff2(veh);
							}
						}
					}
				}
				break;
				case BOAT:
				{
					if (uintptr_t veh = Get_Vehicle_Pointer())
					{
						if (Init_CBoat(veh, vehicle, 1))
						{
							Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));
								
							uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;

							/**(float*)((uintptr_t)veh + 0x08) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh + 0x0C) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh + 0x10) = playerPos.Z;*/

							/*Update_CBoat_Transform(veh + 0x38, veh);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/

							/*uintptr_t vehclass = *(uintptr_t*)(veh);

							Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
							Init_Vehicle_Model(veh);*/

							float facing = *(float*)((uintptr_t)player + 0x784);
							Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);

							*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
							*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
							*(int*)((uintptr_t)veh + 0x7EC) = 1;
							
							uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
							//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

							Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
							Vehicle_Model_Stuff(veh);
							Vehicle_Model_Stuff2(veh);
							//Init_Vehicle_Physics(veh);

							int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

							if (vehtype2 == 9)
							{
								Vehicle_Stuff(veh);
							}
							else if (vehtype2 != 5)
							{
								Vehicle_Stuff2(veh);
							}
						}
					}
				}
				break;
				//case TRAIN:
				//{
				//	if (uintptr_t veh = Get_Vehicle_Pointer())
				//	{
				//		if (Init_CVehicle(veh, vehicle, 1, 1))
				//		{
				//			Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));

				//			uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

				//			*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
				//			*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
				//			*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;

				//			/**(float*)((uintptr_t)veh + 0x08) = playerPos.X + Cam_XVec * 5.0f;
				//			*(float*)((uintptr_t)veh + 0x0C) = playerPos.Y + Cam_YVec * 5.0f;
				//			*(float*)((uintptr_t)veh + 0x10) = playerPos.Z;*/

				//			/*Update_CBoat_Transform(veh + 0x38, veh);

				//			*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
				//			*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
				//			*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/

				//			/*uintptr_t vehclass = *(uintptr_t*)(veh);

				//			Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
				//			Init_Vehicle_Model(veh);*/

				//			float facing = *(float*)((uintptr_t)player + 0x784);
				//			Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);

				//			*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
				//			*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
				//			*(int*)((uintptr_t)veh + 0x7EC) = 1;

				//			uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
				//			//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

				//			Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
				//			Vehicle_Model_Stuff(veh);
				//			Vehicle_Model_Stuff2(veh);
				//			//Init_Vehicle_Physics(veh);

				//			int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

				//			if (vehtype2 == 9)
				//			{
				//				Vehicle_Stuff(veh);
				//			}
				//			else if (vehtype2 != 5)
				//			{
				//				Vehicle_Stuff2(veh);
				//			}
				//		}
				//	}
				//}
				//break;
				case BIKE:
				{
					if (uintptr_t veh = Get_Vehicle_Pointer())
					{
						if (Init_CBike(veh, vehicle, 1))
						{
							Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));
								
							uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;

							/*Update_CBike_Transform(veh + 0x8, 0, 0, 3.49f);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/

							/*uintptr_t vehclass = *(uintptr_t*)(veh);

							Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
							Init_Vehicle_Model(veh);*/

							float facing = *(float*)((uintptr_t)player + 0x784);
							Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);

							*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
							*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
							*(int*)((uintptr_t)veh + 0x7EC) = 1;
							//*(BYTE*)((uintptr_t)veh + 0x928) |= 0x10;

							uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
							//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

							Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
							Vehicle_Model_Stuff(veh);
							Vehicle_Model_Stuff2(veh);
							//Init_Vehicle_Physics(veh);

							int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

							if (vehtype2 == 9)
							{
								Vehicle_Stuff(veh);
							}
							else if (vehtype2 != 5)
							{
								Vehicle_Stuff2(veh);
							}
						}
					}
				}
				break;
				case BICYCLE:
				{
					if (uintptr_t veh = Get_Vehicle_Pointer())
					{
						if (Init_CBicycle(veh, vehicle, 1))
						{
							Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));
							
							uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;

							/*Update_CBike_Transform(veh + 0x8, 0, 0, 3.49f);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/

							/*uintptr_t vehclass = *(uintptr_t*)(veh);

							Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
							Init_Vehicle_Model(veh);*/

							float facing = *(float*)((uintptr_t)player + 0x784);
							Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);
														
							*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
							*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
							*(int*)((uintptr_t)veh + 0x7EC) = 1;
							//*(BYTE*)((uintptr_t)veh + 0x928) |= 0x10;
							
							uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
							//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

							Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
							Vehicle_Model_Stuff(veh);
							Vehicle_Model_Stuff2(veh);
							//Init_Vehicle_Physics(veh);

							int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

							if (vehtype2 == 9)
							{
								Vehicle_Stuff(veh);
							}
							else if (vehtype2 != 5)
							{
								Vehicle_Stuff2(veh);
							}
						}
					}
				}
				break;
				case TRAILER:
				{
					if (uintptr_t veh = Get_Vehicle_Pointer())
					{
						if (Init_CTrailer(veh, vehicle, 1))
						{
							Vehicle_Model_Stuff3(*(short*)(veh + 0x3A));

							uintptr_t veh_matrix = *(uintptr_t*)((uintptr_t)veh + 0x18);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 1.0f;

							/*Update_CBike_Transform(veh + 0x8, 0, 0, 3.49f);

							*(float*)((uintptr_t)veh_matrix + 0x30) = playerPos.X + Cam_XVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x34) = playerPos.Y + Cam_YVec * 5.0f;
							*(float*)((uintptr_t)veh_matrix + 0x38) = playerPos.Z + 4.0f;*/

							/*uintptr_t vehclass = *(uintptr_t*)(veh);

							Init_Vehicle_Model = (_Init_Vehicle_Model)(*(uintptr_t*)(vehclass + 0x168));
							Init_Vehicle_Model(veh);*/

							float facing = *(float*)((uintptr_t)player + 0x784);
							Vehicle_Stuff3(veh, 0.0f, 0.0f, facing + 1.57f);

							*(BYTE*)((uintptr_t)veh + 0x6A) &= 7;
							*(BYTE*)((uintptr_t)veh + 0x6A) |= 0x20;
							*(int*)((uintptr_t)veh + 0x7EC) = 1;
							//*(BYTE*)((uintptr_t)veh + 0x928) |= 0x10;

							uintptr_t vehclass = *(uintptr_t*)(veh + 0x0);
							//uintptr_t vehmodel_class = *(uintptr_t*)(vehmodel);

							Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(*(uintptr_t*)(vehclass + 0xD8));
							Vehicle_Model_Stuff(veh);
							Vehicle_Model_Stuff2(veh);
							//Init_Vehicle_Physics(veh);

							int vehtype2 = *(int*)((uintptr_t)veh + 0x890);

							if (vehtype2 == 9)
							{
								Vehicle_Stuff(veh);
							}
							else if (vehtype2 != 5)
							{
								Vehicle_Stuff2(veh);
							}
						}
					}
				}
				break;
			}
		}
		Destroy_Model(vehicle);
	}
}

enum WEAPONS 
{
	//UNARMED,
	BRASS_KNUCKLES = 1,
	GOLF_CLUB,
	NIGHTSTICK,
	KNIFE,
	BASEBALL_BAT,
	SHOVEL,
	POOL_CUE,
	KATANA,
	CHAINSAW,
	PURPLE_DILDO,
	DILDO,
	VIBRATOR,
	SILVER_VIBRATOR,
	FLOWERS,
	CANE,
	GRENADE,
	TEAR_GAS,
	MOLOTOV_COCKTAIL,
	NINE_MM = 22,
	SILENCED_NINE_MM,
	DESERT_EAGLE,
	SHOTGUN,
	SAWNOFF_SHOTGUN,
	COMBAT_SHOTGUN,
	TEC_9 = 32,
	MICRO_SMG = 28,
	MP5,
	AK_47,
	M4,
	COUNTRY_RIFLE = 33,
	SNIPER_RIFLE,
	RPG,
	HS_ROCKET,
	FLAMETHROWER,
	MINIGUN,
	SATCHEL_CHARGE,
	DETONATOR,
	SPRAYCAN,
	FIRE_EXTINGUISHER,
	CAMERA,
	NIGHT_VISION_GOGGLES,
	THERMAL_GOGGLES,
	PARACHUTE
};


static int weaponEnumMap[] = {
	WEAPONS::BRASS_KNUCKLES, WEAPONS::GOLF_CLUB, WEAPONS::NIGHTSTICK, WEAPONS::KNIFE, WEAPONS::BASEBALL_BAT,
	WEAPONS::SHOVEL, WEAPONS::POOL_CUE, WEAPONS::KATANA, WEAPONS::CHAINSAW, WEAPONS::PURPLE_DILDO,
	WEAPONS::DILDO, WEAPONS::VIBRATOR, WEAPONS::SILVER_VIBRATOR, WEAPONS::FLOWERS, WEAPONS::CANE,
	WEAPONS::GRENADE, WEAPONS::TEAR_GAS, WEAPONS::MOLOTOV_COCKTAIL, WEAPONS::NINE_MM, WEAPONS::SILENCED_NINE_MM,
	WEAPONS::DESERT_EAGLE, WEAPONS::SHOTGUN, WEAPONS::SAWNOFF_SHOTGUN, WEAPONS::COMBAT_SHOTGUN, WEAPONS::TEC_9, 
	WEAPONS::MICRO_SMG, WEAPONS::MP5, WEAPONS::AK_47, WEAPONS::M4, WEAPONS::COUNTRY_RIFLE,
	WEAPONS::SNIPER_RIFLE, WEAPONS::RPG, WEAPONS::HS_ROCKET, WEAPONS::FLAMETHROWER, WEAPONS::MINIGUN,
	WEAPONS::SATCHEL_CHARGE, WEAPONS::DETONATOR, WEAPONS::SPRAYCAN, WEAPONS::FIRE_EXTINGUISHER, WEAPONS::CAMERA,
	WEAPONS::NIGHT_VISION_GOGGLES, WEAPONS::THERMAL_GOGGLES, WEAPONS::PARACHUTE
};

// Give Weapon
typedef void(__fastcall* _Give_Weapon)(uintptr_t ped, WEAPONS ID, int ammo);
_Give_Weapon Give_Weapon;

void Grant_Player_Weapon(WEAPONS weapon)  // grants each individual weapon
{
	uintptr_t playerObj = Get_Player_Object();  // player only gameObject
	//uintptr_t re_ptr = *reinterpret_cast<uintptr_t*>(moduleBase + 0x53A0EA8);

	if (playerObj)
	{
		switch (weapon)
		{
			//case UNARMED:
			//	Request_Model(-1, 1, 0);
			//	//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			//	Load_Model_Now();
			//	Give_Weapon(playerObj, UNARMED, 1);
			//	break;
		case BRASS_KNUCKLES:
			Request_Model(331, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, BRASS_KNUCKLES, 1);
			Destroy_Model(331);
			break;

		case GOLF_CLUB:
			Request_Model(333, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, GOLF_CLUB, 1);
			Destroy_Model(333);
			break;

		case NIGHTSTICK:
			Request_Model(334, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, NIGHTSTICK, 1);
			Destroy_Model(334);
			break;

		case KNIFE:
			Request_Model(335, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, KNIFE, 1);
			Destroy_Model(335);
			break;

		case BASEBALL_BAT:
			Request_Model(336, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, BASEBALL_BAT, 1);
			Destroy_Model(336);
			break;

		case SHOVEL:
			Request_Model(337, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, SHOVEL, 1);
			Destroy_Model(337);
			break;

		case POOL_CUE:
			Request_Model(338, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, POOL_CUE, 1);
			Destroy_Model(338);
			break;

		case KATANA:
			Request_Model(339, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, KATANA, 1);
			Destroy_Model(339);
			break;

		case CHAINSAW:
			Request_Model(341, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, CHAINSAW, 1);
			Destroy_Model(341);
			break;

		case PURPLE_DILDO:
			Request_Model(321, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, PURPLE_DILDO, 1);
			Destroy_Model(321);
			break;

		case DILDO:
			Request_Model(322, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, DILDO, 1);
			Destroy_Model(322);
			break;

		case VIBRATOR:
			Request_Model(323, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, VIBRATOR, 1);
			Destroy_Model(323);
			break;

		case SILVER_VIBRATOR:
			Request_Model(324, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, SILVER_VIBRATOR, 1);
			Destroy_Model(324);
			break;

		case FLOWERS:
			Request_Model(325, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, FLOWERS, 1);
			Destroy_Model(325);
			break;

		case CANE:
			Request_Model(326, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, CANE, 1);
			Destroy_Model(326);
			break;

		case GRENADE:
			Request_Model(342, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, GRENADE, 10);
			Destroy_Model(342);
			break;

		case TEAR_GAS:
			Request_Model(343, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, TEAR_GAS, 10);
			Destroy_Model(343);
			break;

		case MOLOTOV_COCKTAIL:
			Request_Model(344, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, MOLOTOV_COCKTAIL, 10);
			Destroy_Model(344);
			break;

		case NINE_MM:
			Request_Model(346, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, NINE_MM, 100);
			Destroy_Model(346);
			break;

		case SILENCED_NINE_MM:
			Request_Model(347, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, SILENCED_NINE_MM, 40);
			Destroy_Model(347);
			break;

		case DESERT_EAGLE:
			Request_Model(348, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, DESERT_EAGLE, 40);
			Destroy_Model(348);
			break;

		case SHOTGUN:
			Request_Model(349, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, SHOTGUN, 50);
			Destroy_Model(349);
			break;

		case SAWNOFF_SHOTGUN:
			Request_Model(350, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, SAWNOFF_SHOTGUN, 40);
			Destroy_Model(350);
			break;

		case COMBAT_SHOTGUN:
			Request_Model(351, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, COMBAT_SHOTGUN, 30);
			Destroy_Model(351);
			break;

		case TEC_9:
			Request_Model(372, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, TEC_9, 150);
			Destroy_Model(372);
			break;

		case MICRO_SMG:
			Request_Model(352, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, MICRO_SMG, 150);
			Destroy_Model(352);
			break;

		case MP5:
			Request_Model(353, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, MP5, 100);
			Destroy_Model(353);
			break;

		case AK_47:
			Request_Model(355, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, AK_47, 120);
			Destroy_Model(355);
			break;

		case M4:
			Request_Model(356, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, M4, 150);
			Destroy_Model(356);
			break;

		case COUNTRY_RIFLE:
			Request_Model(357, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, COUNTRY_RIFLE, 25);
			Destroy_Model(357);
			break;

		case SNIPER_RIFLE:
			Request_Model(358, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, SNIPER_RIFLE, 21);
			Destroy_Model(358);
			break;

		case RPG:
			Request_Model(359, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, RPG, 200);
			Destroy_Model(359);
			break;

		case HS_ROCKET:
			Request_Model(360, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, HS_ROCKET, 200);
			Destroy_Model(360);
			break;

		case FLAMETHROWER:
			Request_Model(361, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, FLAMETHROWER, 500);
			Destroy_Model(361);
			break;

		case MINIGUN:
			Request_Model(362, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, MINIGUN, 500);
			Destroy_Model(362);
			break;

		case SATCHEL_CHARGE:
			Request_Model(363, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, SATCHEL_CHARGE, 5);
			Destroy_Model(363);
			break;

		case DETONATOR:
			Request_Model(364, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, DETONATOR, 1);
			Destroy_Model(364);
			break;

		case SPRAYCAN:
			Request_Model(365, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, SPRAYCAN, 200);
			Destroy_Model(365);
			break;

		case FIRE_EXTINGUISHER:
			Request_Model(366, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, FIRE_EXTINGUISHER, 200);
			Destroy_Model(366);
			break;

		case CAMERA:
			Request_Model(367, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, CAMERA, 50);
			Destroy_Model(367);
			break;

		case NIGHT_VISION_GOGGLES:
			Request_Model(368, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, NIGHT_VISION_GOGGLES, 1);
			Destroy_Model(368);
			break;

		case THERMAL_GOGGLES:
			Request_Model(369, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, THERMAL_GOGGLES, 1);
			Destroy_Model(369);
			break;

		case PARACHUTE:
			Request_Model(371, 1, 0);
			//Load_Requested_Model(Resource_Ptr(re_ptr), true);
			Load_Model_Now();
			Give_Weapon(playerObj, PARACHUTE, 1);
			Destroy_Model(371);
			break;

		default:
			break;
		}
	}
}

void WEAPONSET1()
{
	uintptr_t playerObj = Get_Player_Object();  // player only gameObject
	//uintptr_t re_ptr = *reinterpret_cast<uintptr_t*>(moduleBase + 0x53A0EA8);

	if (playerObj)
	{
		Request_Model(331, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::BRASS_KNUCKLES, 1);
		Destroy_Model(331);

		Request_Model(336, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::BASEBALL_BAT, 1);
		Destroy_Model(336);

		Request_Model(344, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::MOLOTOV_COCKTAIL, 10);
		Destroy_Model(344);

		Request_Model(346, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::NINE_MM, 100);
		Destroy_Model(346);

		Request_Model(352, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::MICRO_SMG, 150);
		Destroy_Model(352);

		Request_Model(355, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::AK_47, 120);
		Destroy_Model(355);

		Request_Model(349, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::SHOTGUN, 50);
		Destroy_Model(349);

		Request_Model(357, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::COUNTRY_RIFLE, 25);
		Destroy_Model(357);

		Request_Model(359, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::RPG, 200);
		Destroy_Model(359);

		Request_Model(365, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::SPRAYCAN, 200);
		Destroy_Model(365);
	}
}

void WEAPONSET2()
{
	uintptr_t playerObj = Get_Player_Object();  // player only gameObject
	//uintptr_t re_ptr = *reinterpret_cast<uintptr_t*>(moduleBase + 0x53A0EA8);

	if (playerObj)
	{
		Request_Model(335, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::KNIFE, 1);
		Destroy_Model(335);

		Request_Model(342, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::GRENADE, 10);
		Destroy_Model(342);

		Request_Model(348, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::DESERT_EAGLE, 40);
		Destroy_Model(348);

		Request_Model(372, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::TEC_9, 150);
		Destroy_Model(372);

		Request_Model(356, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::M4, 150);
		Destroy_Model(356);

		Request_Model(350, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::SAWNOFF_SHOTGUN, 40);
		Destroy_Model(350);

		Request_Model(358, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::SNIPER_RIFLE, 21);
		Destroy_Model(358);

		Request_Model(361, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::FLAMETHROWER, 500);
		Destroy_Model(361);

		Request_Model(366, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::FIRE_EXTINGUISHER, 200);
		Destroy_Model(366);
	}
}

void WEAPONSET3()
{

	uintptr_t playerObj = Get_Player_Object();  // player only gameObject
	//uintptr_t re_ptr = *reinterpret_cast<uintptr_t*>(moduleBase + 0x53A0EA8);

	if (playerObj)
	{
		Request_Model(341, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::CHAINSAW, 1);
		Destroy_Model(341);

		Request_Model(347, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::SILENCED_NINE_MM, 40);
		Destroy_Model(347);

		Request_Model(353, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::MP5, 100);
		Destroy_Model(353);

		Request_Model(356, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::M4, 150);
		Destroy_Model(356);

		Request_Model(351, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::COMBAT_SHOTGUN, 30);
		Destroy_Model(351);

		Request_Model(360, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::HS_ROCKET, 200);
		Destroy_Model(360);

		Request_Model(363, 1, 0);
		//Load_Requested_Model(Resource_Ptr(re_ptr), true);
		Load_Model_Now();
		Give_Weapon(playerObj, WEAPONS::SATCHEL_CHARGE, 5);
		Destroy_Model(363);
	}
}

void Change_Weather(int selectedItem3)
{
	int* weather_ptr1 = reinterpret_cast<int*>(moduleBase + 0x5301008);
	int* weather_ptr2 = reinterpret_cast<int*>(moduleBase + 0x5300FF0);
	int* weather_ptr3 = reinterpret_cast<int*>(moduleBase + 0x5300FEC);
		
	if (weather_ptr1 && weather_ptr2 && weather_ptr3)
	{
		switch (selectedItem3)
		{
		case 0:  // Sunny
			*weather_ptr1 = 1;
			*weather_ptr2 = 1;
			*weather_ptr3 = 1;
			break;
		case 1:  // Cloudy
			*weather_ptr1 = 4;
			*weather_ptr2 = 4;
			*weather_ptr3 = 4;
			break;
		case 2:  // Rainy
			*weather_ptr1 = 16;
			*weather_ptr2 = 16;
			*weather_ptr3 = 16;
			break;
		case 3:  // Foggy
			*weather_ptr1 = 9;
			*weather_ptr2 = 9;
			*weather_ptr3 = 9;
			break;
		}
	}
}

//HWND Get_Game_HWND()
//{
//	HWND hwnd_ret = *(HWND*)((uintptr_t)moduleBase + 0x52E8498);
//	if (hwnd_ret)
//	{
//		hwnd_ret = *(HWND*)((uintptr_t)hwnd_ret + 0x48);
//		if (hwnd_ret)
//		{
//			hwnd_ret = *(HWND*)((uintptr_t)hwnd_ret + 0x928);
//			hwnd_ret = *(HWND*)((uintptr_t)hwnd_ret + 0x28);
//			return hwnd_ret;
//		}
//	}
//	return NULL;
//}

// Setup | Hook into rendering process of DirectX | Retrieve function pointer to 'present' function which is used for DirectX apps
typedef long(__stdcall* present)(IDXGISwapChain*, UINT, UINT);
typedef HRESULT(__stdcall* ResizeBuffers)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT); //New
present p_present;
present p_present_target;
ResizeBuffers p_resizebuffers; //New
ResizeBuffers p_resizebuffers_target; //New
HWND window = NULL;
bool get_present_pointer()
{
	// ASI loading can happen before the game has a foreground window.
	// Use an owned, hidden window only to discover the DXGI implementation.
	WNDCLASSEXW probeClass{};
	probeClass.cbSize = sizeof(probeClass);
	probeClass.lpfnWndProc = DefWindowProcW;
	probeClass.hInstance = dll_handle;
	probeClass.lpszClassName = L"ImGuiTrainer_DX11Probe";
	if (!TRAINER_LOG_WIN32("RegisterClassExW", RegisterClassExW(&probeClass)))
		return false;

	HWND probeWindow = TRAINER_LOG_WIN32("CreateWindowExW", CreateWindowExW(0, probeClass.lpszClassName, L"",
		WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, dll_handle, nullptr));
	if (!probeWindow)
	{
		UnregisterClassW(probeClass.lpszClassName, dll_handle);
		return false;
	}

	DXGI_SWAP_CHAIN_DESC sd{};
	sd.BufferCount = 2;
	sd.BufferDesc.Width = 100;
	sd.BufferDesc.Height = 100;
	sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	sd.OutputWindow = probeWindow;
	sd.SampleDesc.Count = 1;
	sd.Windowed = TRUE;
	sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
	TrainerLog::Window(sd.OutputWindow, "DX11 discovery window", false);

	IDXGISwapChain* swap_chain = nullptr;
	ID3D11Device* device = nullptr;
	const D3D_FEATURE_LEVEL feature_levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
	const HRESULT result = TRAINER_LOG_STATUS("D3D11CreateDeviceAndSwapChain", D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE,
		nullptr, 0, feature_levels, 2, D3D11_SDK_VERSION, &sd, &swap_chain, &device,
		nullptr, nullptr));
	const bool ready = SUCCEEDED(result) && swap_chain && device;
	if (ready)
	{
		void** p_vtable = *reinterpret_cast<void***>(swap_chain);
		p_present_target = reinterpret_cast<present>(p_vtable[8]);
		p_resizebuffers_target = reinterpret_cast<ResizeBuffers>(p_vtable[13]);
	}
	if (swap_chain) swap_chain->Release();
	if (device) device->Release();
	DestroyWindow(probeWindow);
	UnregisterClassW(probeClass.lpszClassName, dll_handle);
	return ready;
}

void SetupGameHooks()
{
    TrainerLog::Write("Installing existing game hooks.");
    TrainerLog::Flush();
	// Godmode cheat hook
	uintptr_t module_address0 = moduleBase + 0x119AE90;
	JumpBack0 = module_address0 + 15; // Address + length
	TRAINER_LOG_BOOL("Far_Hook Godmode", Far_Hook((void*)module_address0, (void*)Godmode, 15));
	
	// Super Damage / One Hit Kill cheat hook (function Health Top)
	//uintptr_t module_address1 = moduleBase + 0x119B51F;
	//JumpBack1 = module_address1 + 16; // Address + length
	//Far_Hook((void*)module_address1, (void*)OneHitKill, 16);
	
	// Super Damage / One Hit Kill cheat hook (Health)
	uintptr_t module_address1 = moduleBase + 0x119B692;
	JumpBack1 = module_address1 + 16; // Address + length
	TRAINER_LOG_BOOL("Far_Hook OneHitKill", Far_Hook((void*)module_address1, (void*)OneHitKill, 16));
	
	// Super Damage / One Hit Kill cheat hook (Armor)
	uintptr_t module_address1_1 = moduleBase + 0x119AF5F;
	JumpBack1_1 = module_address1_1 + 18; // Address + length
	TRAINER_LOG_BOOL("Far_Hook OHK_Armor", Far_Hook((void*)module_address1_1, (void*)OHK_Armor, 18));

	// Infinite Ammo cheat hook
	uintptr_t module_address2 = moduleBase + 0x13EE914;
	JumpBack2 = module_address2 + 17; // Address + length
	TRAINER_LOG_BOOL("Far_Hook InfiniteAmmo", Far_Hook((void*)module_address2, (void*)InfiniteAmmo, 17));

	// Wanted Level (top of function) cheat hook
	uintptr_t module_address3 = moduleBase + 0x11873B0;
	JumpBack3 = module_address3 + 15; // Address + length
	TRAINER_LOG_BOOL("Far_Hook wanted1", Far_Hook((void*)module_address3, (void*)wanted1, 15));
	// Wanted level function call
	Wanted_Level = (_Wanted_Level)(moduleBase + 0x11875F0);
	
	// get Waypoints cheat hook
	uintptr_t module_address4 = moduleBase + 0x129A45F;
	JumpBack4 = module_address4 + 14; // Address + length
	TRAINER_LOG_BOOL("Far_Hook Waypoints", Far_Hook((void*)module_address4, (void*)Waypoints, 14));

	// Freeze Mission Timer cheat hook
	uintptr_t module_address5 = moduleBase + 0x1186E43;
	JumpBack5 = module_address5 + 18; // Address + length
	TRAINER_LOG_BOOL("Far_Hook MissionTimer", Far_Hook((void*)module_address5, (void*)MissionTimer, 18));

	// Free Mouse Cursor hook
	uintptr_t module_address6 = moduleBase + 0x1DDC300;
	JumpBack6 = module_address6 + 15; // Address + length
	TRAINER_LOG_BOOL("Far_Hook FreeCursor", Far_Hook((void*)module_address6, (void*)FreeCursor, 15));
	
	// Freeze vehicle rotation only while controller vehicle fly is active
	uintptr_t module_address7 = moduleBase + 0x115DE40;
	JumpBack7 = module_address7 + 15; // Address + length
	TRAINER_LOG_BOOL("Far_Hook VehicleFlyRotation", Far_Hook((void*)module_address7, (void*)VehicleFlyRotation, 15));

	// For calling functions from the Main Thread (find what accessed GameObject)
	uintptr_t module_address8 = moduleBase + 0x1175A50;
	JumpBack8 = module_address8 + 14;
	TRAINER_LOG_BOOL("Far_Hook MainThread3", Far_Hook((void*)module_address8, (void*)MainThread3, 14));

	// Pickup Coords (Horseshoes, Oysters, rampages etc.)
	//uintptr_t module_address9 = moduleBase + 0x11757F2;
	//JumpBack9 = module_address9 + 15; // Address + length
	//Far_Hook((void*)module_address9, (void*)PickupCoords, 15);

	// Repair Vehicle function call
	Fix_Vehicle = (_Fix_Vehicle)(moduleBase + 0x138D150);
	// Vehicle Color Changer call
	Color_Changer = (_Color_Changer)(moduleBase + 0x13DCAC0);
	// Vehicle Material Color Changer call
	Material_Color_Changer = (_Material_Color_Changer)(moduleBase + 0x33ABC00);
	
	// Request Model call
	Request_Model = (_Request_Model)(moduleBase + 0x1288560);
	// Get Resource Pointer
	/*uintptr_t func1 = *(uintptr_t*)(moduleBase + 0x03FD4F90 + 0x158);
	Resource_Ptr = (_Resource_Ptr)(func1);*/
	// Load Requested Model call
	//Load_Requested_Model = (_Load_Requested_Model)(moduleBase + 0x3412F30);
	// Load All Models Now call
	Load_Model_Now = (_Load_Model_Now)(moduleBase + 0x128A360);
	// Mark Model As No Longer Needed call
	Destroy_Model = (_Destroy_Model)(moduleBase + 0x128C500);

	// Give Weapon call
	Give_Weapon = (_Give_Weapon)(moduleBase + 0x1222990);

		// call vehicle spawn functions //
	// get vehicle pointer
	Get_Vehicle_Pointer = (_Get_Vehicle_Pointer)(moduleBase + 0x13C6930);
	// Init_Vehicle_Model
	Init_Vehicle_Model = (_Init_Vehicle_Model)(moduleBase + 0);
	// Vehicle Model Stuff
	Vehicle_Model_Stuff = (_Vehicle_Model_Stuff)(moduleBase + 0);
	// Vehicle Model Stuff 2 (Collision)
	Vehicle_Model_Stuff2 = (_Vehicle_Model_Stuff2)(moduleBase + 0x1189AD0);
	// Vehicle Model Stuff 3
	Vehicle_Model_Stuff3 = (_Vehicle_Model_Stuff3)(moduleBase + 0x120D110);
	// Init Vehicle Physics
	/*Init_Vehicle_Physics = (_Init_Vehicle_Physics)(moduleBase + 0x13A07D0);*/
	// Related to Vehicle Wheels maybe?
	Vehicle_Stuff = (_Vehicle_Stuff)(moduleBase + 0x13A07D0);
	Vehicle_Stuff2 = (_Vehicle_Stuff2)(moduleBase + 0x1391710);
	// Vehicle Rotation
	Vehicle_Stuff3 = (_Vehicle_Stuff3)(moduleBase + 0x1070700);
	//Vehicle_Stuff4 = (_Vehicle_Stuff4)(moduleBase + 0x10E6020);

	// Cars //
	Init_CVehicle = (_Init_CVehicle)(moduleBase + 0x1379140);
	// Big Vehicles //
	Init_CBigVehicle = (_Init_CBigVehicle)(moduleBase + 0x13B5210);
	// Quad Bike //
	Init_CQuadBike = (_Init_CQuadBike)(moduleBase + 0x13BCB90);
	// Helicopter //
	Init_CHelicopter = (_Init_CHelicopter)(moduleBase + 0x13AFDE0);
	// Plane //
	Init_CPlane = (_Init_CPlane)(moduleBase + 0x13B64B0);
	// Boat
	Init_CBoat = (_Init_CBoat)(moduleBase + 0x13A79E0);
	// Bike
	Init_CBike = (_Init_CBike)(moduleBase + 0x1395760);
	// Bicycle //
	Init_CBicycle = (_Init_CBicycle)(moduleBase + 0x13A4AE0);
	// Trailer //
	Init_CTrailer = (_Init_CTrailer)(moduleBase + 0x13BE040);

	//window = Get_Game_HWND();
}

// ImGui event handling | message handling | allows interaction with the window's message loop
WNDPROC oWndProc;
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
LRESULT __stdcall WndProc(const HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	static bool ctrlKeyPressed = false;
	static bool F2Pressed = false;
	static bool F3Pressed = false;
	static bool F4Pressed = false;
	static bool F5Pressed = false;

	/*if (ShowMenu == WM_KEYDOWN)
	{
		if (wParam == VK_INSERT)
		{
			ShowMenu = !ShowMenu;
		}
	}*/

	ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam);
	LRESULT captureResult = 0;
	if (TrainerInputCapture::FilterWindowMessage(ShowMenu, hWnd, uMsg, wParam, lParam, captureResult))
	    return captureResult;

	if (ShowMenu)
	{
		switch (uMsg)
		{
			case WM_KEYDOWN:
			{
				return 0;
			}

			case WM_LBUTTONDOWN:
			{
				return 0;
			}

			case WM_LBUTTONUP:
			{
				return 0;
			}

			case WM_LBUTTONDBLCLK:
			{
				return 0;
			}

			case WM_RBUTTONDOWN:
			{
				return 0;
			}

			case WM_RBUTTONUP:
			{
				return 0;
			}

			case WM_RBUTTONDBLCLK:
			{
				return 0;
			}

			case WM_MOUSEWHEEL:
			{
				return 0;
			}

			case WM_MOUSEMOVE:
			{
				return 0;
			}

			case WM_INPUT:
			{
				return 0;
			}
		}
	}
	else
	{
		switch (uMsg)
		{
			case WM_KEYDOWN:
			{
				if (wParam == VK_CONTROL)
				{
					ctrlKeyPressed = true;
				}
				else if (ctrlKeyPressed)
				{
					if (wParam == VK_F2)
					{
						SaveLocation();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					else if (wParam == VK_F3)
					{
						LoadLocation();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					else if (wParam == VK_F4)
					{
						UndoLocation();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					else if (wParam == VK_F5)
					{
						WaypointTeleport();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
				}
			}
			break;

			case WM_KEYUP:
			{
				if (wParam == VK_CONTROL)
				{
					ctrlKeyPressed = false;
				}
				else if (wParam == VK_F2)
				{
					F2Pressed = false;
				}
				else if (wParam == VK_F3)
				{
					F3Pressed = false;
				}
				else if (wParam == VK_F4)
				{
					F4Pressed = false;
				}
				else if (wParam == VK_F5)
				{
					F5Pressed = false;
				}
				break;
			}
		}
	}

	const auto result = CallWindowProc(oWndProc, hWnd, uMsg, wParam, lParam);
	return result;
}

//void InputHandler()
//{
//	for (int i = 0; i < 5; i++) {
//		ImGui::GetIO().MouseDown[i] = false;
//	}
//
//	int Button = -1;
//	if (GetAsyncKeyState(VK_LBUTTON)) {
//		Button = 0;
//	}
//
//	if (Button != -1) {
//		ImGui::GetIO().MouseDown[Button] = true;
//	}
//}

// to align ImGui text
void align_text(const char* text, float width_avail, float padding = 0)
{
	ImVec2 size = ImGui::CalcTextSize(text);
	ImGui::SameLine(((width_avail / 1.1f) - (size.x / 1.1f)) + padding);
	ImGui::Text(text);
}

static void HelpMarker(const char* desc)
{
	ImGui::TextDisabled("(?)");
	if (ImGui::BeginItemTooltip())
	{
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
		ImGui::TextUnformatted(desc);
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}
}

void PlayToggleSound(bool toggle)
{
	if (toggle)
		PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
	else
		PlaySoundA(MAKEINTRESOURCEA(101), dll_handle, SND_RESOURCE | SND_ASYNC);
}

static FontManager fontManager(nameFont, nameFontSize);

WEAPONS weapontogive = BRASS_KNUCKLES;
VEHICLES vehicletospawn = LANDSTALKER;
int giveweapon_counter{};
int giveweapon_counter2{};
int giveweapon_counter3{};
int giveweapon_counter4{};
int spawnvehicle_counter{};
int selected_veh_color = 0;
int veh_colorchange_counter{};
int primary_material_counter{};
int secondary_material_counter{};
__declspec(align(32)) ImVec4 primary_color(0, 0, 0, 0);
__declspec(align(32)) ImVec4 secondary_color(0, 0, 0, 0);

void OrderStuff()
{
	if (Detach_ImGui)
	{
		ReleaseFlightGravity(playerFlightGravity);
		ResetControllerVehicleFlight();
		flightCleanupComplete.store(true);
		return;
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

	if (giveweapon_counter > 0)
	{
		Grant_Player_Weapon(weapontogive);  // give individual weapon
		giveweapon_counter--;
	}

	if (giveweapon_counter2 > 0)
	{
		WEAPONSET1();
		giveweapon_counter2--;
	}

	if (giveweapon_counter3 > 0)
	{
		WEAPONSET2();
		giveweapon_counter3--;
	}

	if (giveweapon_counter4 > 0)
	{
		WEAPONSET3();
		giveweapon_counter4--;
	}

	if (spawnvehicle_counter > 0)
	{
		Create_Vehicle(vehicletospawn);
		spawnvehicle_counter--;
	}

	if (veh_colorchange_counter > 0)
	{
		Change_VehicleColor(selected_veh_color);
		veh_colorchange_counter--;
	}

	uintptr_t vehicleBase_Ptr = mem::FindAddress(moduleBase + 0x53CFB88, { });

	if (vehicleBase_Ptr && primary_material_counter > 0)
	{
		uintptr_t vehicleBase = *(uintptr_t*)(vehicleBase_Ptr);

		if (vehicleBase)
		{
			uintptr_t material = *(uintptr_t*)(vehicleBase + 0x20);
			material = *(uintptr_t*)(material + 0x2D0);
			if (material)
			{
				material = *(uintptr_t*)(material + 0x0);
				if (material)
				{
					uintptr_t material_xF0 = *(uintptr_t*)(material + 0xF0);
					unsigned long value = *(unsigned long*)((uintptr_t)material_xF0);
					__declspec(align(32))
						unknownStruct unkstruct_ = {};
					unkstruct_.field1_ = value;
					Material_Color_Changer(material, unkstruct_, primary_color);
				}
			}
		}
		primary_material_counter--;
	}

	if (vehicleBase_Ptr && secondary_material_counter > 0)
	{
		uintptr_t vehicleBase = *(uintptr_t*)(vehicleBase_Ptr);

		if (vehicleBase)
		{
			uintptr_t material = *(uintptr_t*)(vehicleBase + 0x20);
			material = *(uintptr_t*)(material + 0x2D0 + 2 * 8);
			if (material)
			{
				material = *(uintptr_t*)(material + 0x0);
				if (material)
				{
					uintptr_t material_xF0 = *(uintptr_t*)(material + 0xF0);
					unsigned long value = *(unsigned long*)((uintptr_t)material_xF0);
					__declspec(align(32))
						unknownStruct unkstruct_ = {};
					unkstruct_.field1_ = value;
					Material_Color_Changer(material, unkstruct_, secondary_color);
				}
			}
		}
		secondary_material_counter--;
	}
}

// Prepares for rendering | initializes ImGui | intercept rendering calls, handle ImGui rendering
bool init = false;
//HWND window = NULL;
ID3D11Device* p_device = NULL;
ID3D11DeviceContext* p_context = NULL;
ID3D11RenderTargetView* mainRenderTargetView = NULL;
static long __stdcall detour_present(IDXGISwapChain* p_swap_chain, UINT sync_interval, UINT flags)
{
    TrainerLog::Callback();
	if (flags & DXGI_PRESENT_TEST)
		return TRAINER_LOG_STATUS("Original Present", p_present(p_swap_chain, sync_interval, flags));

	if (!init)
	{
		if (SUCCEEDED(TRAINER_LOG_STATUS("p_swap_chain->GetDevice", p_swap_chain->GetDevice(__uuidof(ID3D11Device), (void**)&p_device))))
		{
			p_device->GetImmediateContext(&p_context);
			DXGI_SWAP_CHAIN_DESC sd{};
			DWORD windowProcess = 0;
			const HRESULT descResult = TRAINER_LOG_STATUS("p_swap_chain->GetDesc", p_swap_chain->GetDesc(&sd));
			if (SUCCEEDED(descResult)) GetWindowThreadProcessId(sd.OutputWindow, &windowProcess);
			if (FAILED(descResult) || !IsWindow(sd.OutputWindow) || windowProcess != GetCurrentProcessId())
			{
				if (p_context) { p_context->Release(); p_context = nullptr; }
				p_device->Release(); p_device = nullptr;
				return TRAINER_LOG_STATUS("Original Present", p_present(p_swap_chain, sync_interval, flags));
			}
			window = sd.OutputWindow;
			TrainerLog::Window(window);
			oWndProc = (WNDPROC)TRAINER_LOG_WIN32("SetWindowLongPtr", SetWindowLongPtr(window, GWLP_WNDPROC, (LONG_PTR)WndProc));
			ImGui::CreateContext();
			ImGuiIO& io = ImGui::GetIO();
			fontManager.LoadFont(io);
			io.ConfigFlags = ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
			TRAINER_LOG_BOOL("ImGui_ImplWin32_Init", ImGui_ImplWin32_Init(window));
			TRAINER_LOG_BOOL("ImGui_ImplDX11_Init", ImGui_ImplDX11_Init(p_device, p_context));
			init = true;
			TrainerLog::Write("ImGui renderer initialization completed; window valid=%s.", IsWindow(window) ? "yes" : "no");
			TrainerLog::Flush();
		}
		else
			return TRAINER_LOG_STATUS("Original Present", p_present(p_swap_chain, sync_interval, flags));
	}
	
	// Hotkeys //
	if (GetAsyncKeyState(VK_INSERT) & 0x8000) {
		if (!insertLast) {
			ShowMenu = !ShowMenu;
			TrainerLog::Menu(ShowMenu);
			insertLast = true;
		}
	}
	else {
		insertLast = false;
	}
		
	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD0) & 0x8000) {
			if (!num0Last) {
				godmode_Flag = !godmode_Flag;  // Godmode hotkey

				PlayToggleSound(godmode_Flag);
				num0Last = true;
			}
		}
		else {
			num0Last = false;
		}
	}
	else {
		num0Last = false;
	}

	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD1) & 0x8000) {
			if (!num1Last) {
				ohk_Flag = !ohk_Flag;  // Super Damage / One Hit Kill hotkey

				PlayToggleSound(ohk_Flag);
				num1Last = true;
			}
		}
		else {
			num1Last = false;
		}
	}
	else {
		num1Last = false;
	}

	if (stamina_Flag)
	{
		uintptr_t stamina_ptr = mem::FindAddress(moduleBase + 0x53EB74C, { });
		//uintptr_t max_stamina_ptr = mem::FindAddress(moduleBase + 0x53EB720, { 0x820 });
		if (stamina_ptr)  // check if null ptr
		{
			*(float*)((uintptr_t)stamina_ptr) = 450.0f;
		}
	}

	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD2) & 0x8000) {
			if (!num2Last) {
				uintptr_t stamina_ptr = mem::FindAddress(moduleBase + 0x53EB74C, { });
				if (stamina_ptr)  // check if null ptr
				{
					staminaValue = *(float*)((uintptr_t)stamina_ptr);
				}

				stamina_Flag = !stamina_Flag;  // Infinite Stamina hotkey

				PlayToggleSound(stamina_Flag);
				num2Last = true;
			}
		}
		else {
			num2Last = false;
		}
	}
	else {
		num2Last = false;
	}
		
	if (wanted_Flag)  // used to freeze wanted
	{
		uintptr_t wanted_level_ptr = mem::FindAddress(moduleBase + 0x53EB728, { 0x2C });  // Wanted Level stars
		uintptr_t chaos_meter_ptr = mem::FindAddress(moduleBase + 0x53EB728, { 0x0 });  // Chaos Meter
		if (wanted_level_ptr && chaos_meter_ptr)  // check if null ptr
		{
			*(DWORD*)((uintptr_t)wanted_level_ptr) = wantedLevel;
			*(DWORD*)((uintptr_t)chaos_meter_ptr) = chaosLevel;
		}
	}

	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD3) & 0x8000) {
			if (!num3Last) {
				uintptr_t wanted_level_ptr = mem::FindAddress(moduleBase + 0x53EB728, { 0x2C });  // Wanted Level stars
				uintptr_t chaos_meter_ptr = mem::FindAddress(moduleBase + 0x53EB728, { 0x0 });  // Chaos Meter
				if (wanted_level_ptr && chaos_meter_ptr)
				{
					wantedLevel = *(DWORD*)((uintptr_t)wanted_level_ptr);
					chaosLevel = *(DWORD*)((uintptr_t)chaos_meter_ptr);
				}

				wanted_Flag = !wanted_Flag;  // Freeze Wanted Level hotkey

				PlayToggleSound(wanted_Flag);
				num3Last = true;
			}
		}
		else {
			num3Last = false;
		}
	}
	else {
		num3Last = false;
	}

	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD4) & 0x8000) {
			if (!num4Last) {
				timer1_Flag = !timer1_Flag;  // Freeze Mission Timer hotkey

				PlayToggleSound(timer1_Flag);
				num4Last = true;
			}
		}
		else {
			num4Last = false;
		}
	}
	else {
		num4Last = false;
	}

	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD5) & 0x8000) {
			if (!num5Last) {
				ammo_Flag = !ammo_Flag;  // Infinite Ammo hotkey

				PlayToggleSound(ammo_Flag);
				num5Last = true;
			}
		}
		else {
			num5Last = false;
		}
	}
	else {
		num5Last = false;
	}

	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD6) & 0x8000) {
			if (!num6Last) {
				pSpeed_Flag = !pSpeed_Flag;  // Player Speed hotkey

				PlayToggleSound(pSpeed_Flag);
				num6Last = true;
			}
		}
		else {
			num6Last = false;
		}
	}
	else {
		num6Last = false;
	}

	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD7) & 0x8000) {
			if (!num7Last) {
				vSpeed_Flag = !vSpeed_Flag;  // Vehicle Speed hotkey

				PlayToggleSound(vSpeed_Flag);
				num7Last = true;
			}
		}
		else {
			num7Last = false;
		}
	}
	else {
		num7Last = false;
	}

	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD8) & 0x8000) {
			if (!num8Last) {
				Repair_Vehicle();  // Repair Vehicle hotkey

				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				num8Last = true;
			}
		}
		else {
			num8Last = false;
		}
	}
	else {
		num8Last = false;
	}

	if (vehicleHP_Flag)
	{
		uintptr_t vehicleBase = *reinterpret_cast<uintptr_t*>(moduleBase + 0x53CFB88);
		if (vehicleBase)
		{
			uintptr_t vehClass = *reinterpret_cast<uintptr_t*>(vehicleBase + 0x0);

			if (vehClass == moduleBase + 0x04322B78) // cars
			{
				*(float*)(vehicleBase + 0x79C) = 1000.0f;
				Fix_Vehicle(vehicleBase);
			}
			else if (vehClass == moduleBase + 0x04324D78) // helicopters
			{
				*(float*)(vehicleBase + 0x79C) = 1000.0f;
			}
			else if (vehClass == moduleBase + 0x04325278) // planes
			{
				*(float*)(vehicleBase + 0x79C) = 1000.0f;
			}
			else if (vehClass == moduleBase + 0x04323E60) // bikes
			{
				*(float*)(vehicleBase + 0x79C) = 1000.0f;
				*(bool*)(vehicleBase + 0x974) = 0;
				*(bool*)(vehicleBase + 0x975) = 0;
			}
			else if (vehClass == moduleBase + 0x04323C00) // bicycles
			{
				*(float*)(vehicleBase + 0x79C) = 1000.0f;
			}
			else if (vehClass == moduleBase + 0x043239A8) // boats
			{
				*(float*)(vehicleBase + 0x79C) = 1000.0f;
			}
		}
	}

	if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
	{
		if (GetAsyncKeyState(VK_NUMPAD9) & 0x8000) {
			if (!num9Last) {
				uintptr_t vehicleHP_ptr = mem::FindAddress(moduleBase + 0x53CFB88, { 0x79C });
				if (vehicleHP_ptr)
				{
					vehicleHP = *(float*)((uintptr_t)vehicleHP_ptr);
				}

				vehicleHP_Flag = !vehicleHP_Flag;  // Infinite Vehicle Health hotkey

				PlayToggleSound(vehicleHP_Flag);
				num9Last = true;
			}
		}
		else {
			num9Last = false;
		}
	}
	else {
		num9Last = false;
	}
	
	if (time_Flag)
	{
		if (GetAsyncKeyState(VK_F6) & 0x8000) {
			if (!f6Last) {
				increase_Time_Of_Day();  // Increase Time hotkey

				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				f6Last = true;
			}
		}
		else {
			f6Last = false;
		}
		if (GetAsyncKeyState(VK_F7) & 0x8000) {
			if (!f7Last) {
				decrease_Time_Of_Day();  // Increase Time hotkey

				PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
				f7Last = true;
			}
		}
		else {
			f7Last = false;
		}
	}
	else {
		f6Last = false;
		f7Last = false;
	}

	fontManager.UpdateFont(ImGui::GetIO());
	ImGui_ImplDX11_NewFrame();
	TrainerNavigation::Configure(ShowMenu, window);
	ImGui_ImplWin32_NewFrame();
	// Refresh the actual presented buffer, including Proton/fullscreen changes.
	ID3D11Texture2D* currentBackBuffer = nullptr;
	HRESULT renderTargetResult = TRAINER_LOG_STATUS("p_swap_chain->GetBuffer", p_swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D),
		reinterpret_cast<void**>(&currentBackBuffer)));
	if (FAILED(renderTargetResult) || !currentBackBuffer)
		return TRAINER_LOG_STATUS("Original Present", p_present(p_swap_chain, sync_interval, flags));

	D3D11_TEXTURE2D_DESC backBufferDesc{};
	currentBackBuffer->GetDesc(&backBufferDesc);
	renderTargetResult = TRAINER_LOG_STATUS("p_device->CreateRenderTargetView", p_device->CreateRenderTargetView(currentBackBuffer, nullptr, &mainRenderTargetView));
	currentBackBuffer->Release();
	if (FAILED(renderTargetResult) || !mainRenderTargetView)
		return TRAINER_LOG_STATUS("Original Present", p_present(p_swap_chain, sync_interval, flags));

	// Keep layout and mouse coordinates in the same space as this backbuffer.
	ImGuiIO& renderIO = ImGui::GetIO();
	const ImVec2 windowDisplaySize = renderIO.DisplaySize;
	renderIO.DisplaySize = ImVec2(static_cast<float>(backBufferDesc.Width), static_cast<float>(backBufferDesc.Height));
	renderIO.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
	if (windowDisplaySize.x > 0.0f && windowDisplaySize.y > 0.0f)
	{
		const float scaleX = renderIO.DisplaySize.x / windowDisplaySize.x;
		const float scaleY = renderIO.DisplaySize.y / windowDisplaySize.y;
		// Convert each raw Win32 event once, even when ImGui defers its processing.
		static unsigned int lastScaledMouseEvent = 0;
		for (ImGuiInputEvent& event : ImGui::GetCurrentContext()->InputEventsQueue)
		{
			if (event.Type == ImGuiInputEventType_MousePos && event.EventId > lastScaledMouseEvent)
			{
				if (event.MousePos.PosX > -FLT_MAX && event.MousePos.PosY > -FLT_MAX)
				{
					event.MousePos.PosX *= scaleX;
					event.MousePos.PosY *= scaleY;
				}
				lastScaledMouseEvent = event.EventId;
			}
		}
	}

	ImGui::NewFrame();
	if (TrainerNavigation::ShouldToggleMenu(window))
	{
	    ShowMenu = !ShowMenu;
	    TrainerLog::Menu(ShowMenu);
	}
	TrainerInputCapture::Update(ShowMenu, window);

	ImGui::GetIO().MouseDrawCursor = ShowMenu;
	if (ShowMenu == true)
	{
		ImGui::SetNextWindowSize(ImVec2(900, 850),ImGuiCond_FirstUseEver);  // sets default window size (width, height)

		const int appearanceStyleColorCount = fontManager.PushStyleColors();
		ImGuiStyle* style = &ImGui::GetStyle();
		style->WindowTitleAlign = ImVec2(0.5, 0.5);
		
		if (ImGui::Begin("Grand Theft Auto: San Andreas - The Definitive Edition (ImGui Trainer)", NULL, ImGuiWindowFlags_NoCollapse))
		{
			fontManager.PushContentTextColor();

			const float scale = fontManager.GetScale();
			if (ImGui::BeginTabBar("MyTabBar"))
			{
				if (ImGui::BeginTabItem("Main"))
				{
					if (ImGui::Checkbox("Godmode", &godmode_Flag))
					{
						PlayToggleSound(godmode_Flag);
					}
					align_text("Numpad 0", ImGui::GetContentRegionAvail().x);
					
					uintptr_t health_ptr = mem::FindAddress(moduleBase + 0x53EB720, { 0x76C });
					uintptr_t armor_ptr = mem::FindAddress(moduleBase + 0x53EB720, { 0x774 });
					if (health_ptr && armor_ptr != NULL)
					{
						float health_value = *reinterpret_cast<float*>(health_ptr);
						float armor_value = *reinterpret_cast<float*>(armor_ptr);

						ImGui::Text("0x%llX", (unsigned long long)(health_ptr));
						ImGui::SameLine();
						ImGui::SetNextItemWidth(80.0f * scale); // Set the width to 80 pixels
						if (ImGui::InputFloat("Health", &health_value, 0.0f, 0.0f, "%.0f", ImGuiInputTextFlags_EnterReturnsTrue))
						{
							// The value has changed; update the memory
							*reinterpret_cast<float*>(health_ptr) = health_value;
						}

						ImGui::Text("0x%llX", (unsigned long long)(armor_ptr));
						ImGui::SameLine();
						ImGui::SetNextItemWidth(80.0f * scale);
						if (ImGui::InputFloat("Armor", &armor_value, 0.0f, 0.0f, "%.0f", ImGuiInputTextFlags_EnterReturnsTrue))
						{
							// The value has changed; update the memory
							*reinterpret_cast<float*>(armor_ptr) = armor_value;
						}
					}

					if (ImGui::Checkbox("Super Damage / One Hit Kill", &ohk_Flag))
					{
						PlayToggleSound(ohk_Flag);
					}
					align_text("Numpad 1", ImGui::GetContentRegionAvail().x);

					if (ImGui::Checkbox("Damage Multiplier", &DamageMultiplier_Flag))
					{
						PlayToggleSound(DamageMultiplier_Flag);
					}
					if (DamageMultiplier_Flag)
					{
						ImGui::SameLine();
						ImGui::SetNextItemWidth(600.0f * scale);
						ImGui::SliderFloat("##DmgMultiplier", &Dmg_Multiplier, 1.0f, 20.0f, "%.0f");
					}
					ImGui::SameLine();
					HelpMarker("Ctrl+Left Click to input value manually. This will allow you to go out of the range provided.");
					
					uintptr_t stamina_ptr = mem::FindAddress(moduleBase + 0x53EB74C, { });
					if (ImGui::Checkbox("Infinite Stamina", &stamina_Flag))
					{
						if (stamina_ptr)
						{
							staminaValue = *(float*)stamina_ptr;
						}

						PlayToggleSound(stamina_Flag);
					}
					align_text("Numpad 2", ImGui::GetContentRegionAvail().x);
																									
					uintptr_t wanted_level_ptr = mem::FindAddress(moduleBase + 0x53EB728, { 0x2C });  // Wanted Level Stars
					uintptr_t chaos_meter_ptr = mem::FindAddress(moduleBase + 0x53EB728, { 0x0 });  // Chaos Meter
					if (ImGui::Checkbox("Wanted Level", &wanted_Flag))
					{
						if (wanted_level_ptr && chaos_meter_ptr)
						{
							wantedLevel = *(DWORD*)wanted_level_ptr;
							chaosLevel = *(DWORD*)chaos_meter_ptr;
						}

						PlayToggleSound(wanted_Flag);
					}

					if (wanted_level_ptr != NULL)
					{
						ImGui::SameLine();
						ImGui::SetNextItemWidth(300.0f * scale); // Set the width to 300 pixels
						if (ImGui::SliderInt("##WantedLevel", (int*)(wanted_level_ptr), 0, 6))
						{
							Set_Wanted(*(int*)(wanted_level_ptr));

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
						ImGui::SameLine();
						HelpMarker("Check the box to freeze Wanted Level. Note: If cops don't come after you (act aloof) at first, then attack them or do some sort of crime for it to take effect.");
					}
					align_text("Numpad 3", ImGui::GetContentRegionAvail().x);
										
					if (ImGui::Checkbox("Freeze Mission Timer", &timer1_Flag))
					{
						PlayToggleSound(timer1_Flag);
					}
					align_text("Numpad 4", ImGui::GetContentRegionAvail().x);

					if (ImGui::Checkbox("Change Time of Day", &time_Flag))
					{
						PlayToggleSound(time_Flag);
					}
					ImGui::SameLine();
					HelpMarker("F6: Increase Time\nF7: Reverse Time\nDon't recommend going higher than 23 hours or lower than 0 hours.");
					if (time_Flag)
					{
						if (ImGui::Button("+", ImVec2(130.0f * scale, 50.0f * scale)))
						{
							increase_Time_Of_Day();
							
							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
						ImGui::SameLine();
						if (ImGui::Button("-", ImVec2(130.0f * scale, 50.0f * scale)))
						{
							decrease_Time_Of_Day();

							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
					}

					int* money_ptr = reinterpret_cast<int*>(moduleBase + 0x53EB808);
					if (money_ptr)
					{
						ImGui::Text("0x%llX", (unsigned long long)(money_ptr));
						ImGui::SameLine();
						int step{ 10000 };
						ImGui::SetNextItemWidth(300.0f * scale); // Set the width to 300 pixels
						if (ImGui::InputScalar("Money", ImGuiDataType_S32, money_ptr, &step, nullptr, nullptr, ImGuiInputTextFlags_EnterReturnsTrue))
						{
							PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
						}
					}

					static const char* items3[] = { "Sunny", "Cloudy", "Rainy", "Foggy" };
					static int selectedItem3 = 0;
					ImGui::Text("Change Weather  ");
					ImGui::SameLine();
					ImGui::SetNextItemWidth(270.0f * scale);
					if (ImGui::Combo("Select an option", &selectedItem3, items3, IM_ARRAYSIZE(items3)))
					{
						Change_Weather(selectedItem3);

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}

					ImGui::EndTabItem();
				}

				if (ImGui::BeginTabItem("Weapon"))
				{
					if (ImGui::Checkbox("Infinite Ammo & No Reload", &ammo_Flag))
					{
						PlayToggleSound(ammo_Flag);
					}
					ImGui::SameLine();
					HelpMarker("Make sure you have at least 1 ammo in your weapon when you use this.");
					align_text("Numpad 5", ImGui::GetContentRegionAvail().x);

					static const char* items2[] = {
						"Brass Knuckles", "Golf Club", "Nightstick", "Knife", "Baseball Bat",
						"Shovel", "Pool Cue", "Katana", "Chainsaw", "Purple Dildo",
						"Dildo", "Vibrator", "Silver Vibrator", "Flowers", "Cane",
						"Grenade", "Tear Gas", "Molotov Cocktail", "Pistol", "Silenced Pistol",
						"Desert Eagle", "Shotgun", "Sawn-off Shotgun", "Combat Shotgun", "Tec-9",
						"Micro SMG/Uzi", "MP5", "AK-47", "M4", "Country Rifle",
						"Sniper Rifle", "RPG", "Heat-Seeking Rocket Launcher", "Flamethrower", "Minigun",
						"Satchel Charge", "Detonator", "Spray Can", "Fire Extinguisher", "Camera",
						"Night Vision Goggles", "Thermal Goggles", "Parachute"
					};
					static int selectedWeapon = 0;
					ImGui::SetNextItemWidth(450.0f * scale);
					if (ImGui::BeginCombo("Select an option", items2[selectedWeapon]))
					{
						bool is_selected = false;

						for (int i = 0; i < IM_ARRAYSIZE(items2); ++i)
						{
							is_selected = false;

							if (i == (int)selectedWeapon)
								is_selected = true;

							if (_stricmp(items2[i], "N/A"))
							{
								if (ImGui::Selectable(items2[i], is_selected))
								{
									selectedWeapon = i;
								}
							}

							if (is_selected)
								ImGui::SetItemDefaultFocus();
						}

						ImGui::EndCombo();
					}
					
					if (ImGui::Button("Give Individual Weapon"))
					{
						weapontogive = (WEAPONS)weaponEnumMap[selectedWeapon];
						giveweapon_counter++;

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::NewLine();

					if (ImGui::Button("Give Weapon Set 1"))
					{
						giveweapon_counter2++;

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}

					if (ImGui::Button("Give Weapon Set 2"))
					{
						giveweapon_counter3++;

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}

					if (ImGui::Button("Give Weapon Set 3"))
					{
						giveweapon_counter4++;

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					
					ImGui::EndTabItem();
				}

				if (ImGui::BeginTabItem("Fly/Teleport"))
				{
					if (ImGui::Checkbox("Player Speed", &pSpeed_Flag))
						PlayToggleSound(pSpeed_Flag);
					ImGui::SameLine();
					HelpMarker("Horizontal movement. Enable Player Fly separately to float and move vertically.\n\nKeyboard:\nhold Left Shift and control direction with mouse\nT - Speed up\nG - Slow down\n\nController:\nhold A and control direction with left stick");
					align_text("Numpad 6", ImGui::GetContentRegionAvail().x);
					if (ImGui::Checkbox("Player Fly", &pFly_Flag))
						PlayToggleSound(pFly_Flag);
					ImGui::SameLine();
					HelpMarker("Float and move vertically. Enable Player Speed separately for horizontal movement.\n\nKeyboard:\nSpace - Upwards\nCaps Lock - Downwards\nT - Speed up\nG - Slow down\n\nController:\nRB - Upwards\nD-pad down - Downwards");
					if (pSpeed_Flag || pFly_Flag)
					{
						ImGui::Text("Player Speed Modifier");
						ImGui::SameLine();
						ImGui::SetNextItemWidth(400.0f * scale);
						ImGui::SliderFloat("##PlayerSpeedSlider", &playerSpeed, 0.05f, 3.0f, "%.2f");
					}

					if (ImGui::Checkbox("Vehicle Speed", &vSpeed_Flag))
						PlayToggleSound(vSpeed_Flag);
					ImGui::SameLine();
					HelpMarker("Horizontal movement. Enable Vehicle Fly separately to float and move vertically.\n\nKeyboard:\nhold Left Shift and control direction with mouse\nT - Speed up\nG - Slow down\n\nController:\nhold A and control direction with left stick");
					align_text("Numpad 7", ImGui::GetContentRegionAvail().x);
					if (ImGui::Checkbox("Vehicle Fly", &vFly_Flag))
						PlayToggleSound(vFly_Flag);
					ImGui::SameLine();
					HelpMarker("Float and move vertically. Enable Vehicle Speed separately for horizontal movement.\n\nKeyboard:\nSpace - Upwards\nCaps Lock - Downwards\nT - Speed up\nG - Slow down\n\nController:\nhold A with RB to go upwards\nhold A with D-pad down to go downwards");
					if (vSpeed_Flag || vFly_Flag)
					{
						ImGui::Text("Vehicle Speed Modifier");
						ImGui::SameLine();
						ImGui::SetNextItemWidth(400.0f * scale);
						ImGui::SliderFloat("##VehicleSpeedSlider", &vehicleSpeed, 0.05f, 3.0f, "%.2f");
					}

					if (ImGui::Button("Save Location"))
					{
						SaveLocation();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Works for vehicle too");
					align_text("Ctrl+F2", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Teleport to Saved Location"))
					{
						LoadLocation();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Works for vehicle too.\nNote: If you're going to use this with vehicle, then I suggest lifting your vehicle in air a bit (with Fly/No Clip) before doing so, otherwise your vehicle might flip upon teleport.");
					align_text("Ctrl+F3", ImGui::GetContentRegionAvail().x);

					if (ImGui::Button("Undo Teleport"))
					{
						UndoLocation();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Works for vehicle too.\nNote: If you're going to use this with vehicle, then I suggest lifting your vehicle in air a bit (with Fly/No Clip) before doing so, otherwise your vehicle might flip upon teleport.");
					align_text("Ctrl+F4", ImGui::GetContentRegionAvail().x);

					/*ImGui::Checkbox("Get Waypoint Coordinates", &waypoint_Flag);
					ImGui::SameLine();
					HelpMarker("Need to activate this so that it fetches the Waypoint coordinates before using 'Teleport to Waypoint'");*/

					if (ImGui::Button("Teleport to Waypoint"))
					{
						WaypointTeleport();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Works for vehicle too.\nNote: If you're going to use this with vehicle, then I suggest lifting your vehicle in air a bit (with Fly/No Clip) before doing so, otherwise your vehicle might flip upon teleport.");
					align_text("Ctrl+F5", ImGui::GetContentRegionAvail().x);

					ImGui::NewLine();
					if (ImGui::TreeNode("Coordinates"))
					{
						uintptr_t playerObj = Get_PlayerVehicle_Object();
						if (playerObj)
						{
							/*float* playerX_ptr = reinterpret_cast<float*>(playerObj + 0x38);
							float* playerY_ptr = reinterpret_cast<float*>(playerObj + 0x3C);
							float* playerZ_ptr = reinterpret_cast<float*>(playerObj + 0x40);*/
							
							uintptr_t playerX = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x30 });
							uintptr_t playerY = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x34 });
							uintptr_t playerZ = mem::FindAddress(moduleBase + 0x53E26F8, { 0x18, 0x38 });
														
							float* playerX_ptr = reinterpret_cast<float*>(playerX);
							float* playerY_ptr = reinterpret_cast<float*>(playerY);
							float* playerZ_ptr = reinterpret_cast<float*>(playerZ);

							ImGui::Text("0x%llX", (unsigned long long)(playerX));
							ImGui::SameLine();
							ImGui::SetNextItemWidth(150.0f * scale);
							ImGui::InputFloat("Coordinate X", playerX_ptr, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue);
							
							ImGui::Text("0x%llX", (unsigned long long)(playerY));
							ImGui::SameLine();
							ImGui::SetNextItemWidth(150.0f * scale);
							ImGui::InputFloat("Coordinate Y", playerY_ptr, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue);
							
							ImGui::Text("0x%llX", (unsigned long long)(playerZ));
							ImGui::SameLine();
							ImGui::SetNextItemWidth(150.0f * scale);
							ImGui::InputFloat("Coordinate Z", playerZ_ptr, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue);

							ImGui::Spacing();
							ImGui::Spacing();
							ImGui::Spacing();
							ImGui::Spacing();

							if (waypointBase)
							{
								float* waypointX_ptr = reinterpret_cast<float*>(waypointBase + 0x0);
								float* waypointY_ptr = reinterpret_cast<float*>(waypointBase + 0x4);
								float* waypointZ_ptr = reinterpret_cast<float*>(waypointBase + 0x8);
								
								ImGui::Text("0x%llX", (unsigned long long)(waypointX_ptr));
								ImGui::SameLine();
								ImGui::SetNextItemWidth(150.0f * scale);
								ImGui::InputFloat("Waypoint X", waypointX_ptr, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue);
								
								ImGui::Text("0x%llX", (unsigned long long)(waypointY_ptr));
								ImGui::SameLine();
								ImGui::SetNextItemWidth(150.0f * scale);
								ImGui::InputFloat("Waypoint Y", waypointY_ptr, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue);
								
								ImGui::Text("0x%llX", (unsigned long long)(waypointZ_ptr));
								ImGui::SameLine();
								ImGui::SetNextItemWidth(150.0f * scale);
								ImGui::InputFloat("Waypoint Z", waypointZ_ptr, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue);
							}
						}

						ImGui::TreePop();
					}

					//ImGui::NewLine();

					//if (ImGui::Button("Teleport to Horseshoe (proximity)"))
					//{
					//	Pickup_Teleport(Horseshoe_Coords);

					//	PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					//}

					//if (ImGui::Button("Teleport to Oyster (proximity)"))
					//{
					//	Pickup_Teleport(Oyster_Coords);

					//	PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					//}

					//if (ImGui::Button("Teleport to Rampage (proximity)"))
					//{
					//	Pickup_Teleport(Rampage_Coords);

					//	PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					//}
					//ImGui::SameLine();
					//ImGui::Text("  >  ");
					////ImGui::SameLine();
					////ImGui::Dummy(ImVec2(10.0f, 0.0f));
					//ImGui::SameLine();
					//if (ImGui::Button("Pass Rampage"))
					//{
					//	/*uintptr_t rampage_ptr = mem::FindAddress(moduleBase + 0x4E420D8, {});

					//	*(BYTE*)rampage_ptr = 0;*/

					//	PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					//}

					//ImGui::SameLine();
					//HelpMarker("Based on proximity to pickup. So this will only teleport you to a pickup item if you are near one. You will have to collect the current pickup in order to proceed to the next one. For example: without passing the current Rampage, you will not be able to teleport to the next one.");

					ImGui::EndTabItem();
				}
				
				if (ImGui::BeginTabItem("Vehicle"))
				{
					if (ImGui::Button("Repair Vehicle"))
					{
						Repair_Vehicle();

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("This will fix any cosmetic and functional damage to your current vehicle. It will not work if you've exited your vehicle.");
					align_text("Numpad 8", ImGui::GetContentRegionAvail().x);
					
					uintptr_t vehicleHP_ptr = mem::FindAddress(moduleBase + 0x53CFB88, { 0x79C });
					if (ImGui::Checkbox("Infinite Vehicle Health", &vehicleHP_Flag))
					{
						if (vehicleHP_ptr)
						{
							vehicleHP = *(float*)vehicleHP_ptr;
						}

						PlayToggleSound(vehicleHP_Flag);
					}
					if (vehicleHP_ptr)
					{
						ImGui::SameLine();
						ImGui::Text(" |  0x%llX", (unsigned long long)(vehicleHP_ptr));
					
						ImGui::SameLine();
						ImGui::SetNextItemWidth(90.0f * scale);
						if (ImGui::InputFloat("##VehicleHP", (float*)vehicleHP_ptr, 0.0f, 0.0f, "%.0f", ImGuiInputTextFlags_EnterReturnsTrue))
						{
							vehicleHP = *(float*)vehicleHP_ptr;
						}
					}
					ImGui::SameLine();
					HelpMarker("This works for your current vehicle. It will not work if you've exited your vehicle. Check the box to freeze Vehicle Health.");
					align_text("Numpad 9", ImGui::GetContentRegionAvail().x);

					static const char* items[] = { 
						"Purple", "Green", "Grove Green", "Yellow", "Pink", "Cherry Red", "Torino Red",
						"Elec.CurrantRed", "Blue", "Bright Blue", "Light Blue", "Ultra Blue", "Petrol Blue", "Arctic Pearl", "Malachite", "Gray",
						"Black", "White" 
					};
					static int selectedItem = 0;

					ImGui::Text("Vehicle Color Changer  ");
					ImGui::SameLine();
					ImGui::SetNextItemWidth(230.0f * scale);
					if (ImGui::Combo("Select an option", &selectedItem, items, IM_ARRAYSIZE(items)))
					{
						selected_veh_color = selectedItem;
						veh_colorchange_counter++;

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}
					ImGui::SameLine();
					HelpMarker("Enter a vehicle then pick your color");

					if (ImGui::ColorEdit3("Primary Color Picker", (float*)&primary_color))
					{
						primary_material_counter++;
					}
					if (ImGui::ColorEdit3("Secondary Color Picker", (float*)&secondary_color))
					{
						secondary_material_counter++;
					}

					ImGui::NewLine();

					ImGui::PushID("MyCombo");
					static const char* items4[] = {
						"Landstalker", "Bravura", "Buffalo", "Linerunner", "Perennial", "Sentinel", "Dumper",
						"Fire Truck", "Trashmaster", "Stretch", "Manana", "Infernus", "Voodoo", "Pony",
						"Mule", "Cheetah", "Ambulance", "Leviathan", "Moonbeam", "Esperanto", "Taxi",
						"Washington", "Bobcat", "Mr. Whoopee", "BF Injection", "Hunter", "Premier",
						"Enforcer", "Securicar", "Banshee", "Predator", "Bus", "Rhino", "Barracks",
						"Hotknife", "Trailer 1", "Previon", "Coach", "Cabbie", "Stallion", "Rumpo",
						"RC Bandit", "Romero", "Packer", "Monster", "Admiral", "Squalo", "Seasparrow",
						"Pizzaboy", "Tram", "Trailer 2", "Turismo", "Speeder", "Reefer", "Tropic",
						"Flatbed", "Yankee", "Caddy", "Solair", "Berkley's RC Van", "Skimmer",
						"PCJ-600", "Faggio", "Freeway", "RC Baron", "RC Raider", "Glendale", "Oceanic",
						"Sanchez", "Sparrow", "Patriot", "Quadbike", "Coastguard", "Dinghy", "Hermes",
						"Sabre", "Rustler", "ZR-350", "Walton", "Regina", "Comet", "BMX", "Burrito",
						"Camper", "Marquis", "Baggage", "Dozer", "Maverick", "News Chopper", "Rancher",
						"FBI Rancher", "Virgo", "Greenwood", "Jetmax", "Hotring Racer", "Sandking",
						"Blista Compact", "Police Maverick", "Boxville", "Benson", "Mesa", "RC Goblin",
						"Hotring Racer 2", "Hotring Racer 3", "Bloodring Banger", "Rancher Lure",
						"Super GT", "Elegant", "Journey", "Bike", "Mountain Bike", "Beagle",
						"Cropduster", "Stuntplane", "Tanker", "Roadtrain", "Nebula", "Majestic",
						"Buccaneer", "Shamal", "Hydra", "FCR-900", "NRG-500", "HPV1000", "Cement Truck",
						"Towtruck", "Fortune", "Cadrona", "FBI Truck", "Willard", "Forklift", "Tractor",
						"Combine Harvester", "Feltzer", "Remington", "Slamvan", "Blade", "Freight",
						"Brown Streak", "Vortex", "Vincent", "Bullet", "Clover", "Sadler",
						"Fire Truck Ladder", "Hustler", "Intruder", "Primo", "Cargobob", "Tampa",
						"Sunrise", "Merit", "Utility Van", "Nevada", "Yosemite", "Windsor", "Monster 2",
						"Monster 3", "Uranus", "Jester", "Sultan", "Stratum", "Elegy", "Raindance",
						"RC Tiger", "Flash", "Tahoma", "Savanna", "Bandito", "Freight Train Flatbed",
						"Streak Train Trailer", "Kart", "Mower", "Dune", "Sweeper", "Broadway",
						"Tornado", "AT-400", "DFT-30", "Huntley", "Stafford", "BF-400", "Newsvan",
						"Tug", "Trailer (Tanker Commando)", "Emperor", "Wayfarer", "Euros", "Hotdog",
						"Club", "Box Freight", "Trailer 3", "Andromada", "Dodo", "RC Cam", "Launch",
						"Police LS", "Police SF", "Police LV", "Police Ranger", "Picador", "S.W.A.T.",
						"Alpha", "Phoenix", "Glendale Damaged", "Sadler Damaged",
						"Baggage Trailer (Covered)", "Baggage Trailer (Uncovered)",
						"Trailer (Stairs)", "Boxville Mission", "Farm Trailer", "Street Clean Trailer"
					};
					static int selectedItem4 = 0;

					ImGui::Text("Vehicle Spawner  ");

					static ImGuiTextFilter filter;

					ImGui::SetNextItemWidth(350.0f * scale);
					if (ImGui::BeginCombo("Select an option", items4[selectedItem4]))
					{
						//ImGui::SameLine();
						ImGui::SetNextItemWidth(350.0f * scale);
						ImGui::InputText("Search Vehicle", filter.InputBuf, IM_ARRAYSIZE(filter.InputBuf));
						filter.Build();
						for (int n = 0; n < IM_ARRAYSIZE(items4); n++)
						{
							if (filter.PassFilter(items4[n]) || filter.InputBuf[0] == '\0')
							{
								bool is_selected = (selectedItem4 == n);
								if (ImGui::Selectable(items4[n], is_selected))
									selectedItem4 = n;
								if (is_selected)
									ImGui::SetItemDefaultFocus();
							}
						}
						ImGui::EndCombo();
					}

					ImGui::PopID();

					if (ImGui::Button("Spawn Vehicle"))
					{
						//vehicletospawn = (VEHICLES)vehicleEnumMap[selectedItem4];
						vehicletospawn = (VEHICLES)(selectedItem4 + 400);
						spawnvehicle_counter++;

						//Create_Vehicle((VEHICLES)vehicleEnumMap[selectedItem4]);  // if i don't want to call from main thread

						PlaySoundA(MAKEINTRESOURCEA(102), dll_handle, SND_RESOURCE | SND_ASYNC);
					}

					ImGui::EndTabItem();
				}

				/*if (ImGui::BeginTabItem("Credits"))
				{
					ImGui::Text("Trainer by Zenbeau.\nSpecial thanks to seifmagdi for his continuous support.");
					ImGui::EndTabItem();
				}*/
				if (ImGui::BeginTabItem("Misc"))
				{
					fontManager.FontCombo(dll_handle);
					fontManager.ColorControls(dll_handle);
					ImGui::EndTabItem();
				}

				ImGui::EndTabBar();
			}
			ImGui::PopStyleColor();
			ImGui::PopStyleColor(appearanceStyleColorCount);
			ImGui::End();
		}
	}
	ImGui::EndFrame();
	ImGui::Render();

	ID3D11RenderTargetView* previousRenderTargets[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
	ID3D11DepthStencilView* previousDepthStencil = nullptr;
	p_context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,
		previousRenderTargets, &previousDepthStencil);
	p_context->OMSetRenderTargets(1, &mainRenderTargetView, nullptr);
	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
	TrainerLog::Submitted(ShowMenu,
		static_cast<int>(ImGui::GetDrawData()->DisplaySize.x), static_cast<int>(ImGui::GetDrawData()->DisplaySize.y),
		ImGui::GetDrawData()->TotalVtxCount, ImGui::GetDrawData()->TotalIdxCount);
	p_context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,
		previousRenderTargets, previousDepthStencil);
	for (ID3D11RenderTargetView* target : previousRenderTargets)
		if (target) target->Release();
	if (previousDepthStencil) previousDepthStencil->Release();
	// Never retain a startup buffer across Present or ResizeBuffers.
	mainRenderTargetView->Release();
	mainRenderTargetView = nullptr;

	const auto result = TRAINER_LOG_STATUS("Original Present", p_present(p_swap_chain, sync_interval, flags));
	if (Detach_ImGui && flightCleanupComplete.load())
		Shutdown();
	return result;
}


HRESULT WINAPI detour_resizebuffers(IDXGISwapChain* swapchain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags)
{
	// Render targets are released after each frame; do not cache a resized buffer.
	return TRAINER_LOG_STATUS("p_resizebuffers", p_resizebuffers(swapchain, BufferCount, Width, Height, NewFormat, SwapChainFlags));
}

DWORD __stdcall EjectThread(LPVOID lpParameter)
{
	Sleep(750);
	TrainerLog::Close();
    FreeLibraryAndExitThread(dll_handle, 0);
	return 0;
}

void Shutdown()
{
    TrainerLog::Write("Shutdown requested; restoring trainer hooks and rendering state.");
    TrainerLog::Flush();
	fontManager.SaveConfiguration();
	// Cleanup
	if (TRAINER_LOG_STATUS("MH_DisableHook", MH_DisableHook(MH_ALL_HOOKS)) != MH_OK) {
		return;
	}
	TrainerInputCapture::Shutdown();
	if (TRAINER_LOG_STATUS("MH_Uninitialize", MH_Uninitialize()) != MH_OK)
	{
		return;
	}
			
			// Restore bytes back when uninjecting cheat //

	// Godmode cheat hook
	uintptr_t module_address0 = moduleBase + 0x119AE90;
	setmemory_back((void*)module_address0, (BYTE*)"\x48\x8B\xC4\x48\x89\x58\x18\x48\x89\x70\x20\x55\x57\x41\x56", 15);

	// Super Damage / One Hit Kill cheat hook (top of Health function)
	/*uintptr_t module_address1 = moduleBase + 0x119B51F;
	setmemory_back((void*)module_address1, (BYTE*)"\x57\x48\x83\xEC\x50\x83\xBA\xE0\x07\x00\x00\x01\x41\x0F\xB6\xE9", 16);*/

	// Super Damage / One Hit Kill cheat hook (Health)
	uintptr_t module_address1 = moduleBase + 0x119B692;
	setmemory_back((void*)module_address1, (BYTE*)"\xF3\x0F\x5C\x47\x08\xF3\x0F\x11\x83\x6C\x07\x00\x00\x40\x84\xED", 16);

	// Super Damage / One Hit Kill cheat hook (Armor)
	uintptr_t module_address1_1 = moduleBase + 0x119AF5F;
	setmemory_back((void*)module_address1_1, (BYTE*)"\x0F\x2F\xC1\x77\x20\xF3\x0F\x11\x47\x04\xF3\x0F\x10\x83\x74\x07\x00\x00", 18);
	
	// Infinite Ammo cheat hook
	uintptr_t module_address2 = moduleBase + 0x13EE914;
	setmemory_back((void*)module_address2, (BYTE*)"\x83\x7B\x08\x00\xC7\x43\x04\x01\x00\x00\x00\x0F\x85\x98\x00\x00\x00", 17);

	// Wanted Level (top of function) cheat hook
	uintptr_t module_address3 = moduleBase + 0x11873B0;
	setmemory_back((void*)module_address3, (BYTE*)"\x48\x89\x5C\x24\x08\x48\x89\x6C\x24\x10\x48\x89\x74\x24\x18", 15);

	// get Waypoints cheat hook
	uintptr_t module_address4 = moduleBase + 0x129A45F;
	setmemory_back((void*)module_address4, (BYTE*)"\xF3\x44\x0F\x10\x4C\xC8\x08\xF3\x44\x0F\x10\x44\xC8\x0C", 14);

	// Freeze Mission Timer cheat hook
	uintptr_t module_address5 = moduleBase + 0x1186E43;
	setmemory_back((void*)module_address5, (BYTE*)"\x41\x89\x8C\x38\xE0\xEA\x1B\x05\x79\x1C\x41\x89\x9C\x38\xE0\xEA\x1B\x05", 18);

	// Free Mouse Cursor hook
	uintptr_t module_address6 = moduleBase + 0x1DDC300;
	setmemory_back((void*)module_address6, (BYTE*)"\x48\x89\x5C\x24\x10\x48\x89\x74\x24\x18\x57\x48\x83\xEC\x20", 15);

	// Freeze Rotation (top of function) hook
	uintptr_t module_address7 = moduleBase + 0x115DE40;
	setmemory_back((void*)module_address7, (BYTE*)"\x48\x83\xEC\x48\xF7\x41\x78\x00\x20\x00\x00\x74\x14\x33\xC0", 15);

	// For calling functions from the Main Thread (find what accessed GameObject)
	uintptr_t module_address8 = moduleBase + 0x1175A50;
	setmemory_back((void*)module_address8, (BYTE*)"\x48\x89\x5C\x24\x20\x55\x56\x57\x41\x54\x41\x55\x41\x56", 14);

	// Pickup Coords (Horseshoes, Oysters, rampages etc.)
	/*uintptr_t module_address9 = moduleBase + 0x11757F2;
	setmemory_back((void*)module_address9, (BYTE*)"\xF2\x0F\x10\x0A\xF3\x0F\x5C\x0D\xF2\x33\x27\x04\x8B\x42\x08", 15);*/

	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();

	if (mainRenderTargetView) { 
	mainRenderTargetView->Release(); 
	mainRenderTargetView = nullptr; }

	if (p_context) { 
	p_context->Release(); 
	p_context = nullptr; }

	if (p_device) {
	p_device->Release();
	p_device = nullptr; }

	TRAINER_LOG_WIN32("SetWindowLongPtr", SetWindowLongPtr(window, GWLP_WNDPROC, (LONG_PTR)(oWndProc)));
	CreateThread(0, 0, EjectThread, 0, 0, 0);
}

//"main" loop
int WINAPI mainthread()
{
    TrainerLog::WorkerSession logSession(dll_handle, "DX11");
	/*while (*(HANDLE*)(moduleBase + 0x548AA50) == NULL)
	{
		Sleep(1250);
	}*/

	Sleep(3000);
		
	bool presentReady = false;
	for (int attempt = 0; attempt < 5 && !presentReady; ++attempt)
	{
		presentReady = TRAINER_LOG_BOOL("get_present_pointer", get_present_pointer());
		if (!presentReady) Sleep(1000);
	}
	if (!presentReady)
		return 1;

	MH_STATUS status = TRAINER_LOG_STATUS("MH_Initialize", MH_Initialize());
	if (status != MH_OK)
	{
		return 1;
	}

	if (TRAINER_LOG_STATUS("MH_CreateHook detour_present", MH_CreateHook(reinterpret_cast<void**>(p_present_target), &detour_present, reinterpret_cast<void**>(&p_present))) != MH_OK) {
		return 1;
	}

	if (TRAINER_LOG_STATUS("MH_CreateHook detour_resizebuffers", MH_CreateHook(reinterpret_cast<void**>(p_resizebuffers_target), &detour_resizebuffers, reinterpret_cast<void**>(&p_resizebuffers))) != MH_OK) {  // new
		return 1;
	}

	if (TRAINER_LOG_STATUS("MH_CreateHook FlightPlayerProcessControl",
		MH_CreateHook((void*)(moduleBase + 0x124EAF0), &FlightPlayerProcessControl,
			reinterpret_cast<void**>(&originalPlayerProcessControl))) != MH_OK)
	{
		MH_Uninitialize();
		return 1;
	}

	SetupGameHooks();
    TrainerLog::Write("Existing game hook setup completed.");
    TrainerLog::Flush();

	if (TRAINER_LOG_STATUS("MH_EnableHook", MH_EnableHook(MH_ALL_HOOKS)) != MH_OK) {
		return 1;
	}

	TrainerLog::Ready();

    while (!Detach_ImGui.load())
	{
        TrainerLog::Heartbeat();
		if (GetAsyncKeyState(VK_MENU) & 0x8000 && GetAsyncKeyState(VK_END) & 0x8000)
		{
			Detach_ImGui = true;
			break;
		}
		Sleep(10);
	}
	return 0;
}


BOOL __stdcall DllMain(HINSTANCE hModule, DWORD dwReason, LPVOID lpReserved)
{
	if (dwReason == DLL_PROCESS_ATTACH)
	{
		dll_handle = hModule;
		CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)mainthread, NULL, 0, NULL);
	}
	else if (dwReason == DLL_PROCESS_DETACH)
	{

	}
	return TRUE;
}
