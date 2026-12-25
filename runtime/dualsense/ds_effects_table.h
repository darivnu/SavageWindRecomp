// The haptic effects, one line each (ds_effects.h). Tune them here. No include guard: included once per use of X.
//
//   X(name, kind, hz0, hz1, noise, amp, attack, body, decay, gap)
//   kind            HIT, or STEP for what repeats all the time (steps, hooves): haptics_steps turns those down apart
//   hz0, hz1        frequency at the start and at the end, in Hz. The actuators answer most at 40-120 Hz
//   noise           0: a pure tone .. 1: rough noise around that frequency (sand, wind)
//   amp             peak at intensity 1 (0..1). The game's own strongest hit comes out at 0.9 with haptics_low_gain 16
//   attack, body, decay   ms. ds_effect_hold stays in the body until the calls stop, and reaches hz1 after `body` ms
//   gap             ms in which the same effect does not start again (one swing that hits three enemies)
//
// Each zone keeps to its own block.

// Sword and other weapons
X(SWORD_HIT,     HIT,   90,  55, 0.15f, 0.90f,  1,  25,  70, 60)
X(WEAPON_BREAK,  HIT,  130,  45, 0.60f, 1.00f,  1,  40, 180, 500)

// Combat taken, shield, bow, explosions
X(DAMAGE_LIGHT,  HIT,  110,  80, 0.10f, 0.45f,  1,  20,  60, 120)
X(DAMAGE_MEDIUM, HIT,   90,  60, 0.15f, 0.70f,  1,  35, 110, 120)
X(DAMAGE_HEAVY,  HIT,   75,  45, 0.20f, 1.00f,  1,  60, 200, 120)
X(SHOCKED,       HIT,  120, 120, 0.60f, 0.70f,  1, 350, 150, 500)
X(FROZEN,        HIT,  120,  60, 0.40f, 0.60f,  5, 120, 200, 500)
X(ICE_BREAK,     HIT,  120,  70, 0.70f, 0.75f,  1,  30,  90, 300)
X(GUARD_HIT,     HIT,  100,  65, 0.35f, 0.60f,  1,  20,  60, 120)
X(GUARD_BREAK,   HIT,   80,  50, 0.30f, 0.85f,  1,  50, 150, 300)
X(SHIELD_BREAK,  HIT,  120,  50, 0.55f, 1.00f,  1,  40, 160, 300)
X(FALL_DAMAGE,   HIT,   70,  42, 0.15f, 1.00f,  1,  50, 180, 300)

// Movement: steps, horse, paraglider, climbing, swimming

#ifdef DS_EFFECTS_TEST  // (tests/test_ds_effects.c)
X(TEST_STEP,     STEP, 100, 100, 0, 0.50f,  2,  40,  40,  0)
#endif
