#pragma once
#include "YWPOffsets.h"
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <libkern/OSCacheControl.h>
#include <vector>
#include <cstring>
#include <cstdio>
#include <string>
#include <cstdint>

namespace YWP {
using namespace YWPOffsets;

struct Patch {
    uintptr_t offset;
    uint32_t word;
};

struct Saved {
    uintptr_t address;
    uint32_t original;
};

struct Feature {
    bool on = false;
    std::vector<Saved> saved;
};

static Feature features[15];
static int speed = 2, delay = 20, damage = 14, slot = 0, big = 3;

static const int delays[] = {5,10,20,30,40,50,55};

static const uint32_t damages[] = {
    13486,23417,31284,41892,52341,61203,72845,81934,
    91247,134862,112384,123847,10384726,20394817,
    30192847,50938472,90384726
};

static const char *names[] = {
    "Speed","Delay","Damage","One hit","Invincible",
    "Skill","Fever","Bonus","Same puni","Big puni",
    "No drop","Straight","Result skip","Level up skip","Clear time"
};

static uintptr_t base() {
    for (uint32_t i = 0; i < _dyld_image_count(); ++i) {
        const char *p = _dyld_get_image_name(i);
        if (!p) continue;

        const char *n = strrchr(p, '/');
        n = n ? n + 1 : p;

        if (strcmp(n, "YWP") == 0)
            return (uintptr_t)_dyld_get_image_header(i);
    }
    return 0;
}

static uint32_t word(const char *hex) {
    unsigned a,b,c,d;
    if (sscanf(hex,"%2x%2x%2x%2x",&a,&b,&c,&d) != 4)
        return 0;

    return a | (b<<8) | (c<<16) | (d<<24);
}

static uint32_t movz(int reg, uint32_t v) {
    return 0xD2800000u | ((v & 65535u)<<5) | reg;
}

static std::vector<Patch> patches(int id) {
    switch (id) {
    case 0: {
        const uint32_t imm[] = {0x70,0,8,16,20};
        return {
            {SpeedCave,word("0008611E")},
            {SpeedCave+4,0x1E601000u|(imm[speed-1]<<13)|2},
            {SpeedCave+8,word("0008621E")},
            {SpeedCave+12,word("872B1914")},
            {SpeedJump,word("77D4E617")}
        };
    }

    case 1: {
        float f = 1.f/delay;
        uint32_t u;
        memcpy(&u,&f,4);
        return {
            {PuzCave,0x52800009u|((u&65535u)<<5)},
            {PuzCave+4,0x72A00009u|((u>>16)<<5)},
            {PuzCave+8,word("3001271E")},
            {PuzCave+12,word("0808301E")},
            {PuzCave+16,word("F8E30714")},
            {PuzJump,word("051CF817")}
        };
    }

    case 2: {
        uint32_t v = damages[damage-1];
        return {
            {DmgCave,0x52800013u|((v&65535u)<<5)},
            {DmgCave+4,0x72A00013u|((v>>16)<<5)},
            {DmgCave+8,word("C9B50314")},
            {DmgJump,word("364AFC17")}
        };
    }

    case 3: return {{HP,word("49010A4B")}};
    case 4: return {{Invincible,word("E0031FAA")}};
    case 5: return {{Skill,word("E103261E")}};
    case 6: return {{Fever,word("E8031F2A")}};
    case 7: return {{Bonus,word("3F00086B")}};

    case 8: {
        const int m[] = {3,1,0,2,4};
        uint32_t v = movz(27,m[slot]);
        return {{TypeFix1,v},{TypeFix2,v}};
    }

    case 9:
        return {{BigSize1,movz(25,big)},{BigSize2,movz(26,big)}};

    case 10: return {{NoDrop,word("00008052")}};
    case 11: return {{Straight,word("E203271E")}};
    case 12: return {{ResultSkip,word("1F040071")}};
    case 13: return {{LevelUpSkip,word("C7050014")}};

    case 14:
        return {
            {ClearTimeSec,word("420180D2")},
            {ClearTimeLong1,word("420180D2")},
            {ClearTimeLong2,word("420180D2")},
            {ClearTimeExtra1,word("420180D2")},
            {ClearTimeExtra2,word("420180D2")},
            {ClearTimeExtra3,word("420180D2")}
        };
    }

    return {};
}

static bool writeWord(uintptr_t a, uint32_t w) {
    mach_port_t task = mach_task_self();

    if (vm_protect(task,a,4,false,
        VM_PROT_READ|VM_PROT_WRITE|VM_PROT_COPY) != KERN_SUCCESS)
        return false;

    kern_return_t r = vm_write(task,a,(vm_offset_t)&w,4);

    sys_icache_invalidate((void*)a,4);

    vm_protect(task,a,4,false,VM_PROT_READ|VM_PROT_EXECUTE);

    return r == KERN_SUCCESS;
}

static bool off(int id) {
    auto &f = features[id];
    bool ok = true;

    for (auto it = f.saved.rbegin(); it != f.saved.rend(); ++it)
        if (!writeWord(it->address,it->original))
            ok = false;

    if (ok) {
        f.saved.clear();
        f.on = false;
    }

    return ok;
}

static bool on(int id) {
    auto &f = features[id];

    if (f.on && !off(id))
        return false;

    uintptr_t b = base();
    if (!b) return false;

    auto p = patches(id);

    for (auto x : p) {
        uint32_t old = 0;
        vm_size_t n = 0;
        uintptr_t a = b + x.offset;

        if (vm_read_overwrite(mach_task_self(),a,4,
            (vm_address_t)&old,&n) != KERN_SUCCESS ||
            n != 4 || !writeWord(a,x.word)) {
            off(id);
            return false;
        }

        f.saved.push_back({a,old});
    }

    f.on = true;
    return true;
}
}
