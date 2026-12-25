// The haptic effects, one line each (ds_effects.h). Tune them here. No include guard: included once per use of X.
//
//   X(name, kind, hz0, hz1, noise, amp, attack, body, decay, gap)
//   kind            HIT, or STEP for what repeats all the time (sliding, wind): haptics_steps turns those down apart.
//                   SOFT is a STEP with a round shape (feet, hands, hooves): it swells and goes with no edge at all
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
// (on top of the blow, what it lands on)
X(HIT_ON_STONE,  HIT,  240, 170, 0.50f, 0.45f,  1,  12,  35, 60)
X(HIT_ON_METAL,  HIT,  300, 260, 0.05f, 0.40f,  1,  15, 170, 60)
X(HIT_ON_WOOD,   HIT,  140, 100, 0.35f, 0.40f,  1,  10,  45, 60)
X(SWING_SWORD,   HIT,   95, 140, 0.55f, 0.22f, 45,  15,  60, 80)
X(SWING_LSWORD,  HIT,   60,  95, 0.55f, 0.38f, 140, 40, 130, 80)
X(SWING_SPEAR,   HIT,  120, 160, 0.40f, 0.20f, 30,  10,  45, 80)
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
X(EXPLOSION,     HIT,   80,  40, 0.45f, 1.00f,  1,  90, 320, 100)
X(BOW_CREAK,     HIT,  110,  90, 0.60f, 0.18f,  4,   6,  22,  60)  // a few while he draws, never once drawn
X(BOW_SHOOT,     HIT,  170,  80, 0.15f, 0.90f,  1,   6,  26, 100)  // the string snaps back: short and dry

// Movement: steps, horse, paraglider, climbing, swimming (which one follows what: effects_movement.c)
// The steps sound all the time: a wide, soft swell and never a tap, told apart by pitch, length and a little roughness.
// On both sides at once they add up: these amplitudes are far below a one-sided tap's for the same strength in the hand.
// They end well before the next foot (350 ms walking, 230 ms sprinting), so that they do not run into a hum.
X(STEP_SOIL,     SOFT,  62,  50, 0.10f, 0.070f, 35,  15,  80, 40)
X(STEP_GRASS,    SOFT,  72,  60, 0.25f, 0.045f, 45,  20,  80, 40)
X(STEP_SAND,     SOFT,  50,  44, 0.35f, 0.100f, 50,  25,  90, 40)  // sand and snow
X(STEP_STONE,    SOFT,  88,  74, 0.00f, 0.085f, 22,  12,  60, 40)  // also ice, glass and bone
X(STEP_WOOD,     SOFT,  70,  54, 0.00f, 0.070f, 25,  15,  80, 40)
X(STEP_METAL,    SOFT, 105,  95, 0.00f, 0.080f, 22,  10,  95, 40)
X(STEP_WATER,    SOFT,  52,  68, 0.35f, 0.075f, 45,  25,  90, 40)  // also bogs
X(CLIMB,         SOFT,  60,  50, 0.15f, 0.065f, 25,  10,  60, 40)  // (a hand, and a foot 100 ms later)
// The ridden horse's hooves: heavier than Link's feet, dull on soft ground and shorter on hard ground.
X(HOOF_SOFT,     SOFT,  55,  46, 0.12f, 0.210f, 20,  12,  58, 25)
X(HOOF_HARD,     SOFT,  80,  66, 0.00f, 0.160f, 14,  10,  46, 25)
X(HOOF_WOOD,     SOFT,  66,  52, 0.00f, 0.190f, 16,  14,  60, 25)
// The paraglider: the cloth catching the wind, then the wind while it lasts (its pitch and strength with the speed).
X(GLIDE_OPEN,    HIT,   60,  95, 0.50f, 0.55f,  4,  50, 120, 400)
X(GLIDE_WIND,    STEP,  60,  60, 0.80f, 0.24f, 200, 100, 250, 0)
// Swimming: the pull of the arms, a dash, and falling into the water.
X(SWIM_STROKE,   STEP,  50,  75, 0.70f, 0.30f, 60,  90, 180, 300)
X(SWIM_DASH,     HIT,   55,  90, 0.60f, 0.50f, 10,  80, 220, 200)
X(WATER_SPLASH,  HIT,   80,  50, 0.75f, 0.70f,  2,  60, 220, 400)
// What slides or rolls under Link (his shield, the Master Cycle's wheels), held while it lasts, and the cycle's engine.
X(SLIDE_SOFT,    STEP,  55,  55, 0.85f, 0.26f, 60,  50, 120, 0)  // snow and sand
X(SLIDE_GRASS,   STEP,  75,  75, 0.70f, 0.26f, 50,  50, 100, 0)
X(SLIDE_HARD,    STEP, 105, 105, 0.45f, 0.30f, 30,  50,  80, 0)
X(CYCLE_ENGINE,  STEP,  48,  48, 0.15f, 0.26f, 80,  50, 200, 0)
X(LAND,          HIT,   70,  45, 0.20f, 0.75f,  1,  30,  90, 150)

// A Guardian's beam (effects_guardian.c): a pulse of its sight, then the shot. The blast itself is damage or an explosion.
X(BEAM_AIM,      HIT,  110, 110, 0.00f, 0.38f,  2,  20,  35,  60)
X(BEAM_FIRE,     HIT,  130,  70, 0.25f, 0.75f,  1,  40, 120, 200)

// What Link keeps up: charging a spin attack, holding something with Magnesis (effects_charge.c)
X(SPIN_CHARGE,   HIT,   60,  60, 0.25f, 0.35f, 40,   1,  60,   0)  // held; the pitch rises with the charge
X(MAGNESIS,      HIT,   50,  50, 0.10f, 0.18f, 80,   1, 120,   0)  // held

// Link's moves and Stasis (effects_moves.c). The moves come often: soft, and STEP
X(ROLL,          STEP,  55,  75, 0.70f, 0.22f, 15,  70,  90, 150)
X(HOP,           STEP,  80, 105, 0.35f, 0.20f,  3,  15,  40, 120)
X(SLIDE,         STEP,  60,  50, 0.85f, 0.24f, 20,  80, 120, 400)  // (short: some slides last one frame)
X(MOUNT,         HIT,   65,  48, 0.20f, 0.40f,  2,  22,  70, 400)
X(PARRY,         HIT,  150, 110, 0.00f, 0.90f,  1,  10,  70, 200)  // a clean, sharp click: nothing like GUARD_HIT
X(DARUK,         HIT,   85,  60, 0.05f, 0.80f,  1,  35, 200, 200)  // Daruk's Protection: a big, round knock
X(FLURRY,        HIT,   55, 125, 0.10f, 0.60f, 60, 120, 160, 500)  // time slows down: a long rising swell
X(STASIS_LOCK,   HIT,  125,  70, 0.00f, 0.45f,  2,  40, 160, 200)
X(STASIS_HIT,    HIT,  150, 150, 0.00f, 0.35f,  1,   8,  25, 50)   // a clean tick on top of the blow
X(TREE_SPLIT,    HIT,   95,  45, 0.75f, 0.60f,  1,  45, 200, 300)
X(STASIS_END,    HIT,   60, 110, 0.30f, 0.75f,  5,  50, 180, 300)

// Link's own state (effects_heartbeat.c): one thump of the two in a beat. Soft and dull: it goes on for a while.
X(HEARTBEAT,     HIT,   60,  45, 0.05f, 0.30f,  8,  25,  70, 100)

// Finding things (effects_items.c): very soft. A chest's lid creaks open; an item is a light touch.
X(CHEST_OPEN,    HIT,   55,  85, 0.75f, 0.26f, 60, 220, 180, 1000)
X(PICKUP,        HIT,  105, 125, 0.00f, 0.18f,  2,  10,  40, 150)  // (the gap: a handful at once is one touch)

// The Champions' abilities (effects_champions.c)
X(GALE_CHARGE,   HIT,   50, 115, 0.60f, 0.45f, 800,  50, 150, 300)  // the wind gathers ...
X(GALE_JUMP,     HIT,  120,  55, 0.45f, 0.90f,  3,  90, 380, 300)  // ... and throws him up
X(FURY,          HIT,  120,  50, 0.55f, 1.00f,  1, 220, 380, 500)
X(GRACE,         HIT,   50,  80, 0.00f, 0.50f, 700, 200, 700, 1000)  // warm: it grows and goes, with no edge

// Free fall (effects_fall.c)
X(FALL_WIND,     STEP,  60,  60, 0.85f, 0.34f, 120,  1, 120,   0)  // held; the speed gives its strength and pitch

#ifdef DS_EFFECTS_TEST  // (tests/test_ds_effects.c)
X(TEST_STEP,     STEP, 100, 100, 0, 0.50f,  2,  40,  40,  0)
#endif
