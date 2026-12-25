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

// Combat taken, shield, bow, explosions

// Movement: steps, horse, paraglider, climbing, swimming (which one follows what: effects_movement.c)
// The steps sound all the time: soft, and told apart by their texture more than by their strength.
X(STEP_SOIL,     STEP,  75,  55, 0.25f, 0.26f,  2,  12,  30, 40)
X(STEP_GRASS,    STEP,  90,  70, 0.60f, 0.18f,  3,  15,  30, 40)
X(STEP_SAND,     STEP,  60,  50, 0.80f, 0.24f,  6,  30,  45, 40)  // sand and snow
X(STEP_STONE,    STEP, 115,  90, 0.05f, 0.24f,  1,   8,  18, 40)  // also ice, glass and bone
X(STEP_WOOD,     STEP,  85,  60, 0.05f, 0.30f,  1,  14,  40, 40)
X(STEP_METAL,    STEP, 160, 140, 0.00f, 0.24f,  1,   8,  60, 40)
X(STEP_WATER,    STEP,  65,  95, 0.70f, 0.26f,  4,  30,  60, 40)  // also bogs
X(CLIMB,         STEP,  70,  55, 0.40f, 0.22f,  2,  14,  35, 40)
X(LAND,          HIT,   70,  45, 0.20f, 0.75f,  1,  30,  90, 150)

#ifdef DS_EFFECTS_TEST  // (tests/test_ds_effects.c)
X(TEST_STEP,     STEP, 100, 100, 0, 0.50f,  2,  40,  40,  0)
#endif
