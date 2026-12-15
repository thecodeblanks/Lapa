#pragma once
// The surface lapa_native.dll offers the C# app. Every struct here is mirrored in Lapa/Native.cs.

#define LP_API extern "C" __declspec(dllexport)

// How hard it snows.
enum LpMode { LP_LIGHT = 0, LP_NORMAL = 1, LP_BLIZZARD = 2 };

struct LpStats {
    int flakes;          // snowflakes and chunks in the air
    int people;          // little people on the screens
    float settled;       // total settled snow, in square points
    int hidden;          // 1 while a full-screen app has the snow faded out
};

// Opens the overlay over every monitor and starts the snow thread. Returns 1 on success.
LP_API int lp_start(int mode, int snowing, int visitors);
LP_API void lp_stop();
LP_API void lp_set_mode(int mode);
// 0 stops new snow from falling; what is already there stays.
LP_API void lp_set_snowing(int snowing);
// 0 hides the overlay altogether and stops the simulation until shown again.
LP_API void lp_set_visible(int visible);
LP_API void lp_clear();
// 0 sends the little visitors home and stops new ones from coming.
LP_API void lp_set_visitors(int on);
LP_API int lp_get_stats(LpStats* out);
LP_API void lp_set_focus(int on);
LP_API void lp_set_sound(int on);
// 1 bursts visitor snowballs on cursor contact; 0 drops them intact into the snow.
LP_API void lp_set_snowballs_burst_on_cursor(int on);
LP_API int lp_get_visible();
