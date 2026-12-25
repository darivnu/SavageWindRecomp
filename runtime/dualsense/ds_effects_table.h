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
X(HIT_SWORD,     HIT,   95,  60, 0.15f, 0.80f,  1,  20,  60, 60)
X(HIT_LSWORD,    HIT,   75,  45, 0.20f, 1.00f,  1,  40, 110, 60)
X(HIT_SPEAR,     HIT,  120,  80, 0.10f, 0.70f,  1,  12,  45, 60)
X(SWING_SWORD,   HIT,   95, 140, 0.55f, 0.22f, 45,  15,  60, 80)
X(SWING_LSWORD,  HIT,   60,  95, 0.55f, 0.38f, 140, 40, 130, 80)
X(SWING_SPEAR,   HIT,  120, 160, 0.40f, 0.20f, 30,  10,  45, 80)
X(WEAPON_BREAK,  HIT,  130,  45, 0.60f, 1.00f,  1,  40, 180, 500)

// Combat taken, shield, bow, explosions

// Movement: steps, horse, paraglider, climbing, swimming

#ifdef DS_EFFECTS_TEST  // (tests/test_ds_effects.c)
X(TEST_STEP,     STEP, 100, 100, 0, 0.50f,  2,  40,  40,  0)
#endif
