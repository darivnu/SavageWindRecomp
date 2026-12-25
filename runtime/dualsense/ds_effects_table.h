// The haptic effects, one line each (ds_effects.h). Tune them here. No include guard: included once per use of X.
//
//   X(name, hz0, hz1, noise, amp, attack, body, decay, gap)
//   hz0, hz1        frequency at the start and at the end, in Hz. The actuators answer most at 40-120 Hz
//   noise           0: a pure tone .. 1: rough noise around that frequency (sand, wind)
//   amp             peak at intensity 1 (0..1). The game's own strongest hit comes out at 0.9 with haptics_low_gain 16
//   attack, body, decay   ms. ds_effect_hold stays in the body until the calls stop, and reaches hz1 after `body` ms
//   gap             ms in which the same effect does not start again (one swing that hits three enemies)
//
// Each zone keeps to its own block.

// Sword and other weapons
X(SWORD_HIT,     90,  55, 0.15f, 0.90f,  1,  25,  70, 60)

// Combat taken, shield, bow, explosions

// Movement: steps, horse, paraglider, climbing, swimming
