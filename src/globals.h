#pragma once
#include <cstdint>
#include <atomic>
#include <Windows.h>

extern "C"
{
    extern uintptr_t moduleBase;

    
    // Godmode
    extern bool godmode_Flag;
    extern uintptr_t JumpBack0;
    
    // One Hit Kill
    extern bool ohk_Flag;
    extern bool DamageMultiplier_Flag;
    extern uintptr_t JumpBack1;
    extern uintptr_t JumpBack1_1;
    extern float Dmg_Val;
    extern float Dmg_Multiplier;
    //extern float negative;
    extern uintptr_t conditionaljumpB;
        
    // Infinite Ammo
    extern bool ammo_Flag;
    extern uintptr_t JumpBack2;
    extern uintptr_t conditionaljumpA;
        
    // Wanted Level
    extern bool wanted_Flag;
    extern uintptr_t JumpBack3;

    // get Waypoints
    //extern bool waypoint_Flag;
    extern uintptr_t waypointBase;
    extern uintptr_t JumpBack4;

    // Freeze Mission Timer
    extern bool timer1_Flag;
    extern uintptr_t JumpBack5;
    extern uintptr_t conditionaljumpD;
    
    // Free Mouse Cursor
    extern bool ShowMenu;
    extern uintptr_t JumpBack6;

    // Main Thread
    extern uintptr_t JumpBack8;

    // Pickup Coords (Hidden packages, rampage, bribes etc.)
    //extern bool Pickup_Flag;
    extern uintptr_t JumpBack9;
    extern uintptr_t Horseshoe_Coords;
    extern uintptr_t Oyster_Coords;
    extern uintptr_t Rampage_Coords;
    extern uintptr_t moduleAddressA;
    //extern uintptr_t moduleAddressB;

    void Shutdown(); // declare prototype here because Shutdown function is located under Endscene one

    void Godmode(); // Declare the Godmode ASM function
    void OneHitKill();
    void OHK_Armor();
    void InfiniteAmmo();
    void wanted1();
    void Repair_Car();
    void Waypoints();
    void MissionTimer();
    void FreeCursor();
    void MainThread3();
    void OrderStuff();
    void PickupCoords();
}

// Shared trainer state and player lookup defined in Main.cpp.
extern HWND window;
extern bool ShowMenu;
extern std::atomic<bool> Detach_ImGui;
uintptr_t Get_Player_Object();


// Disables cheat shortcuts and movement controls, preserving menu/unload access.
extern std::atomic<bool> disableAllHotkeys;
