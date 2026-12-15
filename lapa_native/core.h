#pragma once
// snow_core.dll: the falling and settling snow simulation (Sim, Wind, People*), built from the Swift sources in
// snow_core/ for Windows, with its C bridge (Bridge.swift).
// The DLL sits next to lapa_native.dll and is loaded by full path.

#include <windows.h>

#include <cstdint>
#include <type_traits>

struct SnowCore {
    void (*select)(int32_t);
    void (*free_)();
    int32_t (*settled)();
    void (*init)(float, float, float);
    int32_t (*dim)(int32_t);
    void (*set)(int32_t, float);
    void (*action)(int32_t);
    void (*winBegin)();
    void (*winAdd)(int32_t, float, float, float, float, int32_t);
    void (*winEnd)(float, float, float, float, float, float, float);
    void (*cursor)(float, float, int32_t);
    void (*hands)(int32_t, int32_t);
    int32_t (*step)(float, int32_t);
    intptr_t (*ptr)(int32_t);
    int32_t (*count)(int32_t);
    int32_t (*people)();
    int32_t (*shelves)();
    int32_t (*dig)(float, float, int32_t);
    int32_t (*carve)(float, float, float, float);
    void (*drop)(float, float);
    float (*wind)();

    HMODULE mod = nullptr;

    bool load() {
        if (mod) return true;
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&SnowCore::loadSelf), &self);
        wchar_t path[MAX_PATH];
        DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
        if (!n || n >= MAX_PATH) return false;
        wchar_t* slash = wcsrchr(path, L'\\');
        if (!slash || (slash - path) + 17 >= MAX_PATH) return false;
        wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - path), L"snow_core.dll");
        mod = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!mod) return false;
        bool ok = true;
        auto get = [&](auto& fn, const char* name) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(GetProcAddress(mod, name));
            ok = ok && fn;
        };
        get(select, "sg_select");
        get(free_, "sg_free");
        get(settled, "sg_settled");
        get(init, "sg_init");
        get(dim, "sg_dim");
        get(set, "sg_set");
        get(action, "sg_action");
        get(winBegin, "sg_win_begin");
        get(winAdd, "sg_win_add");
        get(winEnd, "sg_win_end");
        get(cursor, "sg_cursor");
        get(hands, "sg_hands");
        get(step, "sg_step");
        get(ptr, "sg_ptr");
        get(count, "sg_count");
        get(people, "sg_people");
        get(shelves, "sg_shelves");
        get(dig, "sg_dig");
        get(carve, "sg_carve");
        get(drop, "sg_drop");
        get(wind, "sg_wind");
        return ok;
    }

private:
    static void loadSelf() {}
};

// sg_set keys (Bridge.swift) and the ones Lapa added.
enum SgKey { SG_WEATHER = 0, SG_PEOPLE = 8, SG_SNOWING = 16, SG_OWN_FLAKES = 17 };
// sg_action
enum SgAction { SG_STORM = 0, SG_SUMMON = 1, SG_SEND_HOME = 2, SG_FILL = 3, SG_SHOVEL = 4 };
// sg_step's result bits
enum SgFlags { SG_GRID = 1, SG_HARD = 2, SG_CAVE = 4, SG_HANDS = 8, SG_HOLDING = 16 };
