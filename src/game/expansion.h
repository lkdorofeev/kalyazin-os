/* Mineclonia ARMv5, modified 2026-12-18. */
/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Compact additional game state. Included from mine.h after Vec and Kind.
 * Identifiers below refer to the supplied 0.124.1 catalog, not numeric
 * network block IDs. The catalog fingerprint is checked before loading. */
#ifndef MCL_EXPANSION_H
#define MCL_EXPANSION_H
enum {
    ISLAND_GATE=2000,
    BUTTON=339,BUTTON_STONE=363,BUTTON_LAST=366,PLATE=2207,PLATE_LAST=2238,
    LIGHT_CELL=878,DROPPER=934,OBSERVER=1706,ACT_RAIL=1466,ACT_ON=1467,
    CART_CHEST=1468,CART_FUEL=1472,CART_HOPPER=1475,CART_TNT=1478,SADDLE=1516,
    ANVIL=13, BOAT_ACACIA=214, BOAT=228, BOAT_LAST=233, BOW=304,
    BREWER=322, BUCKET=332, LAVA_BUCKET=333, WATER_BUCKET=338,
    COMPARE=521, SUBTRACT=522, COMPARE_ON=523, SUBTRACT_ON=524, COMPOST=529,
    CACTUS=678, CLAY=681, DEAD_BUSH=689, EMERALD=697, INGOT_GOLD=785, LAPIS=797,
    FLOW_LAVA=799, SANDSTONE=832, EMERALD_ORE=851, GOLD_ORE=852, LAPIS_ORE=854,
    SUGAR=861, FLOW_WATER=864, DISPENSER=931, BOOK_MAGIC=1056, ENCHANT=1057,
    HOPPER=1339, LECTERN=1385, SENSOR_RAIL=1470, SENSOR_ON=1471,
    BOOST_RAIL=1473, BOOST_ON=1474, CART=1476, RAIL=1477, POWDER=1498,
    NETHER_WART=1688, PISTON=1990, PISTON_ON=1991, PUSHER=1992,
    STICKY_HEAD=1993, STICKY_PISTON=1994, STICKY_ON=1995, AWKWARD=2001,
    BOTTLE=2020, HEALING=2029, MELON_GOLD=2122, STRENGTH=2123,
    HASTE=2127, WATER_BOTTLE=2146, REPEATER=2323, REPEATER_ON=2328, SMITH=2431
};
enum { LAND_ORIGINAL=1,LAND_WILD=2,LAND_OPEN=3,LAND_FLAT=4,
       LAND_CLIMATE=5,LAND_WILDERNESS=6,LAND_VOID=7,LAND_LEVEL=8 };
/* Origins live in integer block coordinates. Only the current window
 * enters 16.16 math. The positive edge is exclusive, even when the
 * 160-block resident window crosses it. */
enum { WORLD_EDGE=29999984,WORLD_PAD=WORLD_EDGE+80,LAND_TALL=384,
       WORLD_FLOOR=-64,WORLD_SEA=63,SURFACE_SEA=WORLD_SEA-WORLD_FLOOR,
       SURFACE_TOWN=SURFACE_SEA+3 };
enum { LAND_WIDTH=10, LAND_HEIGHT=96, LAND_CELLS=LAND_WIDTH*LAND_WIDTH,
       COLUMN_SIZE=256*LAND_HEIGHT, MAX_DEVICES=192, FLOW_LIMIT=256,
       MAX_RIDES=16, MAX_FLYING=40, MAX_CITIZENS=16 };
typedef struct {
    int32_t cx,cz;
    uint32_t touched,checksum;
    uint8_t used,dirty,wanted,meta,adjacent;
} LandCell;
typedef struct {
    int32_t ox,oz;
    uint32_t serial,created,hits,reads,writes,evictions;
    uint8_t slot[LAND_CELLS]; /* physical slot plus one, 0 for unmapped */
    LandCell cell[LAND_CELLS];
    int radius,failed,loaded,limit,warm;
    struct Sleeping *asleep;
    struct Stashed *stored;
    unsigned sleepers,rooms,stacks,bins;
    int nests,cities; /* Stored in the immutable world descriptor only. */
    uint16_t ship_frame[LAND_CELLS]; /* one local cell offset plus one, or zero */
    int retry_wake,natural,remote; /* in-memory network columns never load or save local terrain */
    char path[PATH_MAX];
    struct ClimateEdge *approach; /* optional seed samples, never a live column */
    uint16_t air[LAND_CELLS]; /* first known-clear row in each physical slot, 0 if unknown */
} Land;
typedef struct {
    int32_t pos;
    uint8_t face,signal,wait,flags;
} Device;
/* Derived links are discarded on a column switch. Index 0 means no
 * neighbour. Save files store only the compact Device records. */
typedef struct {
    uint8_t port[MAX_DEVICES][6],family[MAX_DEVICES],live[MAX_DEVICES],hash[512];
    uint8_t n,topology,dirty,watch,containers,actuators;
} Wiring;
typedef struct {int32_t pos;uint8_t life,delay,dir,liquid;} Flow;
typedef struct {
    Vec at;
    Fx speed;
    uint16_t yaw,kind;
    int8_t dx,dz;
    uint8_t state,pad;
    int32_t origin_x,origin_z;
} Ride;
_Static_assert(sizeof(Ride)==32,"ride state");
typedef struct {
    Vec at,vel;
    uint16_t life,kind;
    uint8_t owner,value,state,pad;
} Flying;
_Static_assert(sizeof(Flying)==32,"particle state");
enum { FIRST_LOG=1,MAKE_TABLE=2,STONE_AGE=4,IRON_AGE=8,SHINE=16,MOLTEN=32,
       NETHER_LIT=64,ENTER_HELL=128,BARTERED=256,FIERY=512,GOT_PEARL=1024,EYES=2048,
       FOUND_GATE=4096,END_LIT=8192,ENTER_END=16384,VICTORY=32768,HOME_AGAIN=65536,
       WITHERING_HEIGHTS=131072,STAR_FOUND=262144,BEACON_LIT=524288,
       ENTER_TRIAL=1048576,TRIAL_WON=2097152,UNLOCKED=4194304,DARK_TRIAL=8388608,
       DARK_VAULT_OPEN=16777216,MACE_MADE=33554432 };
typedef struct {
    uint32_t goals;
    uint16_t fire,haste,regen,shield_delay;
    Stack offhand;
    uint8_t sat10,charge;
    /* Previously padding. The tag distinguishes saved levitation from
     * the uninitialised padding of older travelers. */
    uint8_t lift_ticks,lift_tag;
    uint32_t table_seed;
    /* Potion IDs start at one. Use the existing zero slot for the
     * player-only swimming benefit without changing the save layout. */
    union {Status effect[EF_COUNT];Status dolphin_grace;};
} Traveler;
_Static_assert(__builtin_offsetof(Traveler,table_seed)==32,"keep saved traveler offsets");
static inline unsigned lift_left(const Traveler *p){
    return p->lift_tag==0x5e&&p->lift_ticks<=200?p->lift_ticks:0;
}
enum { SPIRES=10 };
typedef struct {
    Vec pos,target;
    uint16_t hp,yaw,time,crystals;
    uint16_t clock,summon,cycles;
    uint8_t phase,hit,beam,blink;
} Dragon;
typedef struct {
    int32_t ox,oz,home_x,home_z;
    uint16_t strength,speed,bow_ticks,riding;
    Ride rides[MAX_RIDES];
    uint32_t traded,steps,travelled;
    Traveler pack;
    Dragon dragon;
    int16_t gate_x,gate_y,gate_z;
    uint8_t realm_ready,relic;
} Progress;
typedef struct {
    int bed,work,door; /* physical addresses plus one */
    int target,next;uint16_t stall,day;
    uint8_t owner,profession,phase,stock,door_ticks,repath,waypoint,journey;
    uint8_t route[32];
} Citizen;
#endif
