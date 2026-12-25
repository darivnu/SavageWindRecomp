// The game's contact events (a foot on the ground, a landing, a weapon on something), read for the haptic effects.
//
// The game sends every one of them through one function, which plays its sound and its particles (1.9.0 0x70011f1ab4;
// tools/patches.py _haptic_contact hooks it past its "is it on" check). The hook only reads: the game's event, its
// registers and its behaviour stay as they are.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// The event's type, in the order of the game's own list of names.
typedef enum {
    CONTACT_DEFAULT, CONTACT_NORMAL_HIT, CONTACT_IMPACT_HIT, CONTACT_ARROW_HIT, CONTACT_GUARD, CONTACT_GUARD_JUST,
    CONTACT_BITA_LOCK_HIT, CONTACT_WIND_BARRIER_HIT, CONTACT_MONSTER_PUNCH, CONTACT_WEAPON_RAISE_SHOCK,
    CONTACT_WOODCUTTER, CONTACT_TREE_SPLIT, CONTACT_HORSE_STEP, CONTACT_HORSE_WILD_STEP, CONTACT_LAND,
    CONTACT_PLAYER_STEP, CONTACT_ENEMY_GIANT_STEP, CONTACT_ANIMAL_STEP, CONTACT_ENEMY_GOLEM_STEP, CONTACT_PLAYER_LAND,
    CONTACT_PLAYER_LADDER_STEP, CONTACT_REMAINS_FIRE_STEP, CONTACT_COMMON_ENEMY_STEP, CONTACT_NPC_STEP,
    CONTACT_PLAYER_CLIMB, CONTACT_GANON_BEAST_STEP, CONTACT_GANON_STEP, CONTACT_BITA_LOCK_START, CONTACT_BITA_LOCK_END,
    CONTACT_TYPE_COUNT
} ContactType;

// The limb of a step, a landing or a climbing move.
enum { CONTACT_FOOT_L = 0xe, CONTACT_FOOT_R = 0xf, CONTACT_HAND_L = 0x1a, CONTACT_HAND_R = 0x1b };

// The materials, in the order of the game's own list of names (its first ones; the rest are not grounds).
typedef enum {
    MATERIAL_UNDEFINED, MATERIAL_SOIL, MATERIAL_STONE, MATERIAL_SAND, MATERIAL_METAL, MATERIAL_WIRE_NET, MATERIAL_GRASS,
    MATERIAL_WOOD, MATERIAL_WATER, MATERIAL_SNOW, MATERIAL_ICE, MATERIAL_LAVA, MATERIAL_BOG, MATERIAL_HEAVY_SAND,
    MATERIAL_CLOTH, MATERIAL_GLASS, MATERIAL_BONE, MATERIAL_ROPE, MATERIAL_CHAR_CONTROL, MATERIAL_RAGDOLL,
    MATERIAL_SURFING, MATERIAL_GUARDIAN_FOOT, MATERIAL_HEAVY_SNOW,
} ContactMaterial;

// One contact, read out of the game's event.
typedef struct {
    unsigned type;        // ContactType
    unsigned limb;        // CONTACT_FOOT_L...: steps, landings and climbing
    unsigned kind;        // of a hit (the game's own number)
    unsigned material_a;  // ContactMaterial; in a step, the walker's own (MATERIAL_CHAR_CONTROL)
    unsigned material_b;  // the other side's: the ground, in a step
    float speed;          // of who takes the step, in metres per frame at 30 fps: Link walks at ~.05 and runs at ~.19
    float land_power;     // of a landing: past 10 the game plays its normal sound, past 100 its large one
    unsigned climb;       // 1 weak, 2 strong, 3 hard
    unsigned flags;       // the game's own bits
    float at[3];          // where it happens, in the world; not checked: it may not be a number
    // The actor the contact is about: who takes the step, lands or climbs, but who RECEIVES a hit (seen in play: a
    // Moriblin's spear on Link comes with Link's name). Every actor around sends contacts, not only Link.
    bool is_link;    // it is Link: his own step, or a hit he takes. Never a hit he lands
    uint64_t actor_at;  // its guest address: only to compare it
    char actor[48];  // its name ("GameROMPlayer", "Npc_TamourHatago004"); "" when unknown
} HapticContact;

// event: the game's event (guest address), alive for the call only. Called on the game's threads.
// SAVAGEWIND_LOG_CONTACTS=1 logs every event.
void rt_haptic_contact(uint64_t event);
