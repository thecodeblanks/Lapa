#pragma once
// The snow itself: flakes in the air and the snow that settles on window tops and the taskbar.
// Everything is in overlay pixels, (0, 0) at the top-left of the virtual screen.

#include <windows.h>

#include <cstdint>
#include <vector>

struct Rng {
    uint32_t s = 0x9E3779B9u;
    float next() {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return float(s >> 8) * (1.0f / 16777216.0f);
    }
    float range(float a, float b) { return a + (b - a) * next(); }
};

struct Flake {
    float x, y, vx, vy, r, phase, drift;
    uint8_t kind;          // 0 a snowflake, 1 a chunk of settled snow thrown loose
    float mass = 0;        // cross-sectional snow volume; preserved when ledges shed
    float kickY = 0;       // transient cursor wake; vy remains the weather's terminal fall speed
};

constexpr uintptr_t kFloorKey = uintptr_t(1) << 62;

// A surface snow settles on: a window's top edge or the top of a monitor's taskbar.
struct Ledge {
    uintptr_t key = 0;     // the HWND, or kFloorKey | monitor index for a floor
    bool floor = false;
    int z = 0;             // z-order, 0 topmost; floors are below every window
    float left = 0, top = 0;
    std::vector<float> h;  // snow height per column
    std::vector<float> cap;
    std::vector<uint8_t> vis;
    float spill = 0;       // snow pushed off either end, thrown as a chunk once there is enough
    float seed = 0;
    std::vector<float> hard; // 0 fresh powder, 1 old compacted snow
    float cornice[2] = {};
    float age = 0;
    float right() const { return left + float(h.size()) * 3.0f; }
};

// A visitor in a parka. Stands on a ledge (key + lx, so it rides along with its window), or is free in the air.
struct Person {
    // Village artwork was authored around a 60%-sized person. The scene transform
    // below restores one original drawing point to one physical pixel at 100% DPI.
    static constexpr float DRAWING_SCALE = 0.60f;
    enum class Mode : uint8_t { Walk, Climb, Fall, Down };
    enum class Job : uint8_t { Arrive, Wander, Idle, Roll, Carry, Decorate, Admire, Fight, Leave,
        BuildIgloo, Wood, Warm, Sled, Tree, Dig, Angel, Drinks, Cover, Traverse, Cross, Lift };
    int id = 0;
    uintptr_t key = 0;
    float lx = 0;            // feet, along the ledge from its left end
    float x = 0, y = 0;      // feet, overlay pixels (kept up to date every step)
    float vx = 0, vy = 0;
    Mode mode = Mode::Walk;
    Job job = Job::Arrive;
    Job homeJob = Job::Wander;
    int dir = 1;             // facing: 1 right, -1 left
    float target = 0;        // lx to walk to
    float sledTop = -1, sledEnd = -1;   // the run chosen for this sled ride (lx)
    float jobT = 0;          // time left in the current job or pose
    float visit = 0;         // time left before going home
    float phase = 0;         // walk cycle
    float angle = 0;         // lying down: 0 upright, +-pi/2 flat
    float throwT = 0, throwCd = 0;
    int foe = -1;            // id of the person being pelted
    int snowman = -1;        // id of the snowman being built
    int stage = 0;           // 0 base, 1 middle, 2 head
    float ballR = 0, ballLx = 0, rolled = 0;
    float climbBottom = 0;   // for climbing: where the side of the window starts
    int coat = 0;
    bool leaving = false;
    bool gone = false;
    float downT = 0;         // time left lying in the snow after a hit or a fall
    float downSide = 1;      // which way they went over
    bool child = false, inside = false, held = false, cursorAim = false, traveler = false;
    int site = -1, taskPhase = 0, team = 0;
    float taskT = 0, cargo = 0, wave = 0, footprintT = 0, cursorCd = 3, waveCd = 0;
    bool grudge = false;     // knocked over by the cursor: throws back at it once up
    float size = DRAWING_SCALE, lastStampX = -100000;
    float drink=0;
    int crossing=-1, crossRole=0, crossPhase=0;  // crossing.cpp: 1 thrower, 2 catcher
    int liftId=-1;          // building or heading for this lift (crossing.cpp)
    bool riding=false;      // climbing inside a lift's cabin instead of on a ladder
    bool gun=false;         // found a snowball blaster in a chest
    bool crawl=false;       // on the belly in a tunnel, digging forward
    float berserk=0, shootCd=0;
    float enterTo=-1;        // still walking in from the screen edge to this lx (villagers)
    int monitor = -1;
};

struct Snowman {
    int id = 0;
    uintptr_t key = 0;
    float lx = 0;
    float r[3] = {};
    int parts = 0;           // balls stacked so far
    bool done = false;       // eyes, carrot and arms on
    int hat = 0;
    float x = 0, y = 0;      // base of the bottom ball, overlay pixels
    bool carrot = true;
};

struct Snowball {
    float x, y, vx, vy, r;
    int from;                // thrower id
    float mass = 0;
    int monitor = -1;
    bool cursorDeflected = false; // already slowed by the cursor; stays whole until landing
    bool pellet = false;          // a blaster's shot: small and fast, knocks people down for longer
};

struct Monitor { RECT bounds; float floor = 0, dpi = 1; };

// A rope line between two windows, built by visitors (crossing.cpp). First by hand: one climbs each window and
// they swing a rope across until it is caught. Later, with more experience, a catapult shoots the rope over long
// gaps and even from one monitor to the other. Once caught it becomes a cable car.
struct Crossing {
    uintptr_t a = 0, b = 0;          // left window, right window
    int thrower = -1, catcher = -1;  // person ids
    int state = 0;                   // 0 crew on the way, 1 throwing, 2 tightening, 3 cable car running
    bool catapult = false;
    float t = 0;                     // seconds in this state
    float tryT = 0;                  // seconds into the current throw
    int tries = 0;
    bool flying = false, caught = false;
    float rx = 0, ry = 0, rvx = 0, rvy = 0;   // the rope's end (or the catapult shot) while flying
    float build = 0;                 // catapult construction, 0..1
    float runT = 0;                  // cable car clock
    bool broken = false;
};

// The third invention: a lift up the side of a window, from the ground to its top. One visitor builds it; from
// then on everyone going up or down that side rides it. It stays as long as the window does.
struct Lift {
    int id = 0;
    uintptr_t win = 0, ground = 0;   // the window, and the ledge its foot stands on
    int side = -1;                   // -1 the window's left edge, +1 its right edge
    float build = 0;                 // 0..1
    int builder = -1;
    float carY = 0;                  // the cabin's floor, overlay pixels
};
struct Footprint { uintptr_t key; float lx, life, size; int side; };
struct Icicle { uintptr_t key; float lx, y, length, grow, drip; bool bottom; float lastX=0,lastY=0; };
struct Spark { float x,y,vx,vy,life,r; int color; };
struct Bird { uintptr_t key=0; float x=0,y=0,lx=0,vx=0,vy=0,t=0,phase=0; int state=0,dir=1; };
struct Cat { uintptr_t key=0; float lx=0,x=0,y=0,vy=0,t=0,phase=0; int state=0,dir=1; bool carrot=false; };
struct Village {
    uintptr_t key=0;
    float center=0, y=0, dpi=1;
    float igloo=0, fire=0, tree=0, tunnel=0, sled0=0, sled1=0;
    int blocks=0, wood=0, ornaments=0;
    float smoke=0;   // seconds of smoke after the fire went out
    float extraIgloo[2]={}; int extraBlocks[2]={}; int extraCount=0;   // more igloos once the first stands
    int upgrade=0;   // 1 lanterns at the doors, 2 a chimney, 3 a flag on top
    float chestT=0; int chests=0, loot=-1; float lootT=0; bool shovel=false;   // treasure under the snow
    float fireBase=-1;                     // snow height under the logs when the fire was lit
    float heap=0, spoil=0;                 // snow carried to make a drift to tunnel into; snow dug out of it
    float base[3]={-1,-1,-1};              // each igloo's levelled floor (snow height), once it is started
    float blockStock=0, flame=0, treePlanted=0, tunnelDug=0, walls[2]={}, angel=0;
    bool populated=false;
};
struct Audit {
    int crossings=0, ballCrossings=0, flakeCrossings=0, blocks=0, wood=0, rides=0,
        planted=0, decorated=0, dug=0, angels=0, drinks=0, hits=0, cursorThrows=0,
        pickedPeople=0, scoops=0, icicleBreaks=0, birdFlights=0, carrots=0, cursorHits=0, cursorKnockdowns=0,
        cursorDeflections=0, flakeSweeps=0;
};

// When set, the settled snow lives in the snow core's simulation (snow_core.dll) instead of in the ledges' columns:
// every frame the stage copies the core's pile heights into the ledges, and every change people make goes back
// through here. x is overlay pixels, base is the ledge's line (window top or floor), delta in pixels of height
// over one 3 px column (negative removes snow). Returns how much was really taken or added.
struct SnowSink {
    virtual float change(float x, float base, float delta) = 0;
    // Hollow out a tunnel slice at the bottom of the snow: x0..x0+w, from base up h (overlay pixels), keeping
    // the roof. Returns the area of snow taken out, in square pixels.
    virtual float carve(float x0, float base, float w, float h) = 0;
    virtual ~SnowSink() = default;
};

struct WinInfo {
    HWND hwnd;
    RECT r;                // overlay pixels
    bool ledge;            // snow may settle on its top edge
};

class Sim {
public:
    static constexpr float COL = 3.0f;   // column width in pixels

    Sim(int w, int h);
    void setBounds(int w, int h);
    // wins in z-order, topmost first. floors are the monitors' work areas.
    void setWindows(const std::vector<WinInfo>& wins, const std::vector<RECT>& floors, float dt);
    void setCursor(float x, float y, bool valid);
    void step(float dt);
    void clear();
    void setMonitors(const std::vector<Monitor>& value);
    static constexpr float SCENE_SCALE = 1.0f / Person::DRAWING_SCALE;
    float dpiAt(float x, float y) const;
    float sceneScaleAt(float x, float y) const { return SCENE_SCALE*dpiAt(x,y); }
    int monitorAt(float x, float y) const;
    void hands(bool mitten, bool down);
    void localClock(int hour, bool celebrate);
    bool capturing() const { return mitten; }
    float windSpeed() const { return wind(); }
    bool focus=false, night=false, newyear=false;
    RECT focusRect{};
    std::vector<Monitor> monitors;
    std::vector<Village> villages;
    std::vector<Footprint> footprints;
    std::vector<Icicle> icicles;
    std::vector<Spark> sparks;
    std::vector<Bird> birds;
    Cat cat;
    Audit audit;
    float heldRadius=0, handX=0, handY=0;
    int heldPerson=-1;
    float crunch=0, thud=0;

    int mode = 1;
    bool snowing = true;
    bool visitors = true;
    bool snowballsBurstOnCursor = true;
    bool demo = false;       // LAPA_DEMO set: ledges start snowy and visitors come quickly, for trying things out
    float scale = 1.0f;         // original drawing points to pixels at 100% DPI; monitor DPI is applied locally
    int w, h;
    float time = 0;
    std::vector<Flake> flakes;
    std::vector<Ledge> ledges;
    std::vector<Person> people;
    std::vector<Snowman> snowmen;
    std::vector<Snowball> balls;
    std::vector<Crossing> crossings;
    std::vector<Lift> lifts;
    int tech = 0;               // 0 none yet, 1 ropes by hand, 2 catapults, 3 lifts
    float liftT = 30;
    float techT = 0;

    // Where a crossing's rope is tied: the inner top corners of its two windows. False if either is gone.
    bool crossEnds(const Crossing& c, float& ax, float& ay, float& bx, float& by) const;
    const Lift* liftFor(uintptr_t win, int side) const;
    float liftX(const Lift& f) const;
    float groundBelow(float x, float top, const Ledge** under = nullptr) const;   // nearest surface below, or -1
    struct EdgeLadder { float x, top, bottom; };
    std::vector<EdgeLadder> edgeLadders;   // ladders left standing at screen edges where a floor goes up
    bool fireSheltered(const Village& v, const Ledge& l, float lx) const;
    SnowSink* sink = nullptr;   // the snow core owns the snow (see SnowSink)
    float settled() const;
    float addSnow(Ledge& l, int i, float amt);    // through the sink when there is one
    float takeSnow(Ledge& l, int i, float amt);
    const Ledge* ledge(uintptr_t key) const;
    // Whether the ledge's snow is in view at overlay x.
    static bool visibleAt(const Ledge& l, float x);
    static float surface(const Ledge& l, float lx);
    // Whether a window above z-order z covers overlay point (x, y).
    bool hiddenAt(float x, float y, int z) const;

private:
    struct Occ { RECT r; int z; };
    std::vector<Occ> occ;
    std::vector<std::pair<uintptr_t, int>> index;  // ledge key -> position in ledges, sorted
    std::vector<uintptr_t> shaken;                 // ledges shaken hard in the last survey
    Rng rng;
    int nextId = 1;
    float visitT = 8;

    Ledge* ledgeMut(uintptr_t key);
    Person* person(int id);
    Snowman* snowmanById(int id);
    void visitors_(float dt);
    void spawnVisitor();
    void think(Person& p);
    void stepPerson(Person& p, float dt);
    void stepBalls(float dt);
    void dropOff(Person& p, float vx, float vy);
    // The throw (People.throwShot): a little aim error, flat when near, a high lob upwards, 1.7 s at most.
    void aimShot(float hx, float hy, float tx, float ty, float d, float& vx, float& vy);
    void crumbleSnowman(const Snowman& s);
    bool runAt(const Ledge& l, float lx, float& a, float& b) const;
    float spawnAcc = 0;
    float cx = 0, cy = 0, pcx = 0, pcy = 0, cvx = 0, cvy = 0;
    float cursorStill = 0;   // seconds the cursor has rested (people wave at a resting cursor)
    float sweepX=0,sweepY=0;
    bool cValid = false, pValid = false;

    float wind() const;
    void makeCap(Ledge& l);
    void computeVis();
    void deposit(Ledge& l, int i, float amt);
    void relax(Ledge& l);
    void brush(float dt);
    void chunk(float x, float y, float vx, float vy, float r, float mass=0);
    void crumble(const Ledge& l, float fraction, float vx, float vy);
    void villageStep(float dt);
    bool villagePerson(Person& p, float dt);
    void makeVillages();
    void extras(float dt);
    void crossings_(float dt);
    bool crossingPerson(Person& p, float dt);
    bool liftPerson(Person& p, float dt);
    void lifts_(float dt);
    float crossT = 20;
    void cursorPeople(float dt);
    bool transfer(Person& p, const Ledge& l);
    bool joinsFloor(const Ledge& l, int dir) const;
    float carveAt(Ledge& l, float lx, float w, float h);      // a tunnel slice (snow core) or, without it, from the top
    void levelIgloos(float dt);
    void shoot(Person& p, float tx, float ty);
    bool armedPerson(Person& p, float dt);
    void moveFire(Village& v, const Ledge& l);   // another monitor's floor continues past this end
    void stamp(Person& p, float dt);
    float digAt(uintptr_t key, float lx, float radius, float amount);
    bool mitten=false, button=false, previousButton=false;
    float heldMass=0, physicsT=0, extraT=0, fireworksT=0, crossingT=10;
    bool populated=false, primed=false;
};
