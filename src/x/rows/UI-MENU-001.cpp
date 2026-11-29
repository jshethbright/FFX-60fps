// SPDX-License-Identifier: Apache-2.0
#include "../fps60.h"

static const uint8_t* g_menu_counter = nullptr;

// The native getter returns a byte in EAX and preserves ECX and EDX. Some
// of these draw paths call it directly on the assumption that it does.
static int __cdecl selection_clock() {
    const int counter = *g_menu_counter;
    if (g_disabled || !row_UIMENU001.on) return counter;

    // Read the clock once per menu tick so nested draw checks use the same
    // phase, even when they straddle a wall-clock transition. Bit 1 is used
    // by pointer and list draws, bit 4 by scroll cues and the standalone fix.
    static int last_counter = -1;
    static int phase = 0;
    if (counter != last_counter) {
        last_counter = counter;
        phase = ((GetTickCount64() / 267) & 1) ? 0x12 : 0;
    }
    return phase;
}

static __declspec(naked) int __cdecl h_selection_clock() {
    __asm {
        push ecx
        push edx
        call selection_clock
        pop edx
        pop ecx
        ret
    }
}

static bool install() {
    // Draw-only users of the menu counter. The Abilities member cursor can
    // test the phase before calling the shared flashing-pointer renderer.
    static const struct {
        const char* label;
        const char* signature;
        uint32_t gva;
    } checks[] = {
        {"UI-MENU-001 party selection", "E8 18 C7 FE FF 99 2B C2 D1 F8 A8 01 0F 84", 0x8BD543},
        {"UI-MENU-001 alternate party selection", "E8 D8 C3 FE FF 99 2B C2 D1 F8 A8 01 0F 84", 0x8BD883},
        {"UI-MENU-001 small pointer", "E8 18 A3 FE FF A8 02 74 06 83 7D 10 00", 0x8BF943},
        {"UI-MENU-001 shared pointer", "E8 D5 96 FE FF A8 ?? 74 0A 83 7D 10 00 0F 85", 0x8C0586},
        {"UI-MENU-001 Abilities member", "E8 DD 20 FE FF 99 2B C2 D1 F8 A8 01 74 0A 80 7E 45", 0x8C7B7E},
        {"UI-MENU-001 selected row", "E8 18 1C FE FF 99 2B C2 D1 F8 A8 01 74 4B D9 05", 0x8C8043},
        {"UI-MENU-001 alternating list markers", "E8 03 16 FE FF 8B 5D 08 99 2B C2 D1 F8 03 C7 24 01", 0x8C8658},
        {"UI-MENU-001 scroll arrows", "E8 E2 C0 FC FF 8B 55 10 C1 E0 03 25 FF 00 00 00", 0x8DDB79},
        {"UI-MENU-001 alternate row marker", "E8 CF 86 FC FF 99 2B C2 D1 F8 A8 01 74 40 D9 05", 0x8E158C},
    };

    constexpr unsigned count = sizeof(checks) / sizeof(checks[0]);
    uint8_t* sites[count] = {};
    for (unsigned i = 0; i < count; i++) {
        sites[i] = sig_find_unique(checks[i].label, checks[i].signature, checks[i].gva);
        if (!sites[i]) return false;
    }

    uint8_t* getter = call_target(sites[0]);
    if (!getter || getter[0] != 0x0F || getter[1] != 0xB6 || getter[2] != 0x05 || getter[7] != 0xC3) return false;
    const uint8_t large_pointer_mask = sites[3][6];
    if (large_pointer_mask != 0x02 && large_pointer_mask != 0x10) return false;
    for (auto* site : sites) {
        if (call_target(site) != getter) return false;
    }
    g_menu_counter = read_abs(getter + 3);
    if (!g_menu_counter) return false;

    void* clock = (void*)&h_selection_clock;
    for (unsigned i = 0; i < count; i++) {
        if (patch_call_rel32(sites[i], getter, clock)) continue;
        while (i > 0) patch_call_rel32(sites[--i], clock, getter);
        return false;
    }
    return true;
}

Row row_UIMENU001 = {
    "UI-MENU-001",
    "synchronize field-menu selection flashes independently of the frame rate",
    1, install, nullptr, nullptr, 0
};
