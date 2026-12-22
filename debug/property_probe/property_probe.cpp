/* A probe for debug builds only: the properties of each player and of each move, to know which value
 * to change when a card's move or a player's stat is changed later (an item, or a card made stronger).
 *
 * In Practice mode it writes properties.log, beside the mod:
 *   - each player's action as it changes, with where the player is and which way they face;
 *   - each move's frame data when it ends: startup, active and recovery frames, its cancel options, the
 *     card and skill level it was played at, the kinds of object it made, and each word of the Player
 *     it changed (named or not, to find what SokuLib has not named), counted in game; and its advantage
 *     on hit or block, once both players can act again;
 *   - each card drawn and each card that left the hand, and the skill levels as they change;
 *   - each hit or block that lands, with what it changed of both players (damage, limit, meter, ...);
 *   - the weather as it changes;
 *   - each player's state (HP, spirit, card gauge, combo, timers, multipliers) as it changes, in
 *     SokuLib's names, with the action it changed in. Values that move every frame are written only
 *     when something happens: a timer when it is set, jumps, or runs out, and a gauge (spirit, red HP)
 *     when it falls, starts to refill, and stops, with how fast it refilled;
 *   - the fields only the player's character has (SokuLib's class for it), as they change;
 *   - the properties of each pose the first time it is shown (by the player or one of its objects):
 *     its frame flags, the image it is drawn with (the rest of its sprite is in the effect probe's
 *     effects.log), its boxes (collision, hurt, attack) and, when it can hit, damage, proration,
 *     limit, stun, card gain, attack level and attack flags, read from the character's pattern data;
 *   - each object (bullet, effect) as it appears, its HP, hit count and graze counter as they change,
 *     and when it goes, with its counts of same-tier bullet contacts and graze frames then (a bullet's
 *     density number and graze resistance, which the character's code holds; see the README).
 * Nothing about the player or the machine is written. Release builds leave it out. */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "internal.h"
#include "property_probe.h"

#ifdef NDEBUG

void property_probe_frame(void) {
}

#else

using SokuLib::v2::CharacterFrameData;
using SokuLib::v2::GameObject;
using SokuLib::v2::GameObjectBase;
using SokuLib::v2::Player;

#define SEEN_MAX 16384
#define OBJECTS_MAX 512
#define SPANS_MAX 16
#define MOVE_OBJECTS_MAX 16   /* kinds of object (action and sequence) a move line lists */
#define ADVANTAGE_FRAMES_MAX 600   /* frames to wait for both players to be free before giving up */
#define HAND_MAX 16
#define SKILLS_MAX 32
#define CARD_WINDOW 2      /* frames between a card leaving the hand and its move starting, either way */
#define RAW_WORDS (sizeof(Player) / 4)
#define GAUGE_IDLE 10      /* frames a gauge must stay still for its refill to count as over */

/* How a value's changes are written, so that values that move every frame do not fill the log. */
enum change_kind {
    CHANGE_ANY,     /* every change */
    CHANGE_TIMER,   /* when it leaves 0, reaches 0, or jumps by more than 1 (it was set) */
    CHANGE_GAUGE    /* every fall, the start of a refill, and its end with how fast it went (players only) */
};

typedef struct {
    const char *name;
    int kind;
    double (*read)(const GameObjectBase *base);
    int offset;   /* where it is in its object, to name raw words; -1 for none */
} field;

/* A field by its SokuLib name, read from what every object has, from a player, or from a bullet. A
 * Player and a GameObject start with their GameObjectBase, so its offsets hold in both. */
#define BASE_FIELD(kind, member) \
    { #member, kind, [](const GameObjectBase *base) -> double { return (double)base->member; }, \
      (int)offsetof(GameObjectBase, member) }
#define PLAYER_FIELD(kind, member) \
    { #member, kind, [](const GameObjectBase *base) -> double { return (double)((const Player *)base)->member; }, \
      (int)offsetof(Player, member) }
/* A word of an object's unnamed bytes, by the bytes' name and where in them it starts. */
#define OBJECT_WORD(member, at) \
    { #member "+" #at, CHANGE_TIMER, [](const GameObjectBase *base) -> double { \
          return (double)*(const int *)((const char *)&((const GameObject *)base)->member + (at)); }, \
      (int)offsetof(GameObject, member) + (at) }
/* One of the floats an object was created with (customData), 0 when it has none. */
#define OBJECT_CUSTOM(index) \
    { "customData[" #index "]", CHANGE_TIMER, [](const GameObjectBase *base) -> double { \
          const float *data = ((const GameObject *)base)->customData; \
          return data ? (double)data[index] : 0.0; }, -1 }

/* One bit of a player's comboModifiers, by SokuLib's name for it (bits have no offset). */
#define COMBO_BIT(name, mask) \
    { "comboModifiers." name, CHANGE_ANY, [](const GameObjectBase *base) -> double { \
          return (double)((((const Player *)base)->comboModifiers.value & (mask)) != 0); }, -1 }
#define OBJECT_FIELD(kind, member) \
    { #member, kind, [](const GameObjectBase *base) -> double { return (double)((const GameObject *)base)->member; }, \
      (int)offsetof(GameObject, member) }

static const field g_player_fields[] = {
    BASE_FIELD(CHANGE_ANY, hp),
    BASE_FIELD(CHANGE_ANY, maxHP),
    PLAYER_FIELD(CHANGE_GAUGE, redHP),
    PLAYER_FIELD(CHANGE_GAUGE, currentSpirit),
    PLAYER_FIELD(CHANGE_ANY, maxSpirit),
    PLAYER_FIELD(CHANGE_TIMER, spiritRegenDelay),
    PLAYER_FIELD(CHANGE_GAUGE, timeWithBrokenOrb),   /* climbs to about 4790, then an orb mends */
    PLAYER_FIELD(CHANGE_ANY, handInfo.cardGauge),
    PLAYER_FIELD(CHANGE_ANY, handInfo.cardCount),
    PLAYER_FIELD(CHANGE_ANY, comboCount),
    PLAYER_FIELD(CHANGE_ANY, comboDamage),
    PLAYER_FIELD(CHANGE_ANY, comboLimit),
    PLAYER_FIELD(CHANGE_ANY, realLimit),
    PLAYER_FIELD(CHANGE_ANY, comboRate),
    COMBO_BIT("liftAttack", 0x01),
    COMBO_BIT("smashAttack", 0x02),
    COMBO_BIT("borderResist", 0x04),
    COMBO_BIT("chainArt", 0x08),
    COMBO_BIT("chainSpell", 0x10),
    COMBO_BIT("counter", 0x20),
    BASE_FIELD(CHANGE_ANY, forcedCounterHits),
    PLAYER_FIELD(CHANGE_ANY, damageLimited),
    PLAYER_FIELD(CHANGE_ANY, chargedAttack),
    PLAYER_FIELD(CHANGE_ANY, skillCancelsUsed[0]),
    PLAYER_FIELD(CHANGE_ANY, skillCancelsUsed[1]),
    PLAYER_FIELD(CHANGE_ANY, skillCancelsUsed[2]),
    PLAYER_FIELD(CHANGE_ANY, skillCancelsUsed[3]),
    PLAYER_FIELD(CHANGE_ANY, skillCancelsUsed[4]),
    PLAYER_FIELD(CHANGE_TIMER, untech),
    BASE_FIELD(CHANGE_TIMER, hitStop),
    BASE_FIELD(CHANGE_ANY, collisionType),
    BASE_FIELD(CHANGE_ANY, collisionLimit),
    BASE_FIELD(CHANGE_ANY, superArmorDamageTaken),
    BASE_FIELD(CHANGE_ANY, counterHitDmgMultiplier),
    BASE_FIELD(CHANGE_ANY, skillIndex),
    PLAYER_FIELD(CHANGE_ANY, skillCancelCount),
    PLAYER_FIELD(CHANGE_ANY, groundDashCount),
    PLAYER_FIELD(CHANGE_ANY, airDashCount),
    PLAYER_FIELD(CHANGE_TIMER, spellStopCounter),
    PLAYER_FIELD(CHANGE_TIMER, timeStop),
    PLAYER_FIELD(CHANGE_TIMER, meleeInvulTimer),
    PLAYER_FIELD(CHANGE_TIMER, grabInvulTimer),
    PLAYER_FIELD(CHANGE_TIMER, projectileInvulTimer),
    PLAYER_FIELD(CHANGE_TIMER, grazeTimer),
    PLAYER_FIELD(CHANGE_TIMER, confusionDebuffTimer),
    PLAYER_FIELD(CHANGE_TIMER, SORDebuffTimer),
    PLAYER_FIELD(CHANGE_TIMER, healCharmTimer),
    PLAYER_FIELD(CHANGE_TIMER, riverMistCounter),
    PLAYER_FIELD(CHANGE_TIMER, riverMistTimer),
    PLAYER_FIELD(CHANGE_TIMER, magicPotionTimeLeft),
    PLAYER_FIELD(CHANGE_TIMER, stopwatchTimeLeft),
    PLAYER_FIELD(CHANGE_TIMER, dragonStarTimeLeft),
    PLAYER_FIELD(CHANGE_ANY, sacrificialDolls),
    PLAYER_FIELD(CHANGE_ANY, controlRod),
    PLAYER_FIELD(CHANGE_ANY, tenguFans),
    PLAYER_FIELD(CHANGE_ANY, drops),
    PLAYER_FIELD(CHANGE_TIMER, dropInvulTimeLeft),
    PLAYER_FIELD(CHANGE_ANY, spotlightStrength),
    PLAYER_FIELD(CHANGE_ANY, isBELocked),
    PLAYER_FIELD(CHANGE_TIMER, spellBgTimer),
    /* General-purpose values each character's code uses as a move needs, named only by place. Timers,
     * so one that counts a frame at a time does not fill the log. */
    PLAYER_FIELD(CHANGE_TIMER, gpShort[0]),
    PLAYER_FIELD(CHANGE_TIMER, gpShort[1]),
    PLAYER_FIELD(CHANGE_TIMER, gpShort[2]),
    PLAYER_FIELD(CHANGE_TIMER, gpShort[3]),
    PLAYER_FIELD(CHANGE_TIMER, gpShort[4]),
    PLAYER_FIELD(CHANGE_TIMER, gpShort[5]),
    PLAYER_FIELD(CHANGE_TIMER, gpFloat[0]),
    PLAYER_FIELD(CHANGE_TIMER, gpFloat[1]),
    PLAYER_FIELD(CHANGE_TIMER, gpFloat[2]),
    PLAYER_FIELD(CHANGE_TIMER, gpFloat[3]),
    PLAYER_FIELD(CHANGE_TIMER, gpFloat[4]),
    PLAYER_FIELD(CHANGE_TIMER, gpFloat[5]),
    PLAYER_FIELD(CHANGE_ANY, weatherId),
    PLAYER_FIELD(CHANGE_ANY, attackPower),
    PLAYER_FIELD(CHANGE_ANY, defensePower),
    PLAYER_FIELD(CHANGE_ANY, speedPower),
    PLAYER_FIELD(CHANGE_ANY, bonusProration),
    PLAYER_FIELD(CHANGE_ANY, spellDmgMultiplier),
    PLAYER_FIELD(CHANGE_ANY, specialDmgMultiplier),
    PLAYER_FIELD(CHANGE_ANY, meterGainMultiplier),
    PLAYER_FIELD(CHANGE_ANY, lifeStealMultiplier),
    PLAYER_FIELD(CHANGE_ANY, discardMultiplier),
    PLAYER_FIELD(CHANGE_ANY, reflectDamageMultiplier),
    PLAYER_FIELD(CHANGE_ANY, grimoireCount),
    PLAYER_FIELD(CHANGE_ANY, speedXMultiplier),
    PLAYER_FIELD(CHANGE_ANY, speedYMultiplier),
};
#define PLAYER_FIELD_COUNT ((int)(sizeof g_player_fields / sizeof g_player_fields[0]))

static const field g_object_fields[] = {
    BASE_FIELD(CHANGE_ANY, hp),
    BASE_FIELD(CHANGE_ANY, maxHP),
    BASE_FIELD(CHANGE_ANY, collisionLimit),
    BASE_FIELD(CHANGE_ANY, collisionType),
    BASE_FIELD(CHANGE_TIMER, hitStop),
    OBJECT_FIELD(CHANGE_ANY, grazeCounter),
    OBJECT_FIELD(CHANGE_ANY, otherProjectileHit),
    OBJECT_FIELD(CHANGE_ANY, layer),
    /* What SokuLib has not named on a bullet, to find where its density tier is kept: pose data holds
     * none (two bullets of different tiers had the same). Timers, so a value moving every frame is quiet;
     * the "new" line gives them all. customData is what the character's code passed at creation. */
    OBJECT_FIELD(CHANGE_TIMER, unknown360),
    OBJECT_FIELD(CHANGE_TIMER, unknown362),
    OBJECT_FIELD(CHANGE_TIMER, gpShort[0]),
    OBJECT_FIELD(CHANGE_TIMER, gpShort[1]),
    OBJECT_FIELD(CHANGE_TIMER, gpShort[2]),
    OBJECT_FIELD(CHANGE_TIMER, gpShort[3]),
    OBJECT_FIELD(CHANGE_TIMER, gpShort[4]),
    OBJECT_FIELD(CHANGE_TIMER, gpShort[5]),
    OBJECT_FIELD(CHANGE_TIMER, gpFloat[0]),
    OBJECT_FIELD(CHANGE_TIMER, gpFloat[1]),
    OBJECT_FIELD(CHANGE_TIMER, gpFloat[2]),
    OBJECT_WORD(unknown384, 0),
    OBJECT_WORD(unknown384, 4),
    OBJECT_WORD(unknown384, 8),
    OBJECT_WORD(unknown384, 12),
    OBJECT_CUSTOM(0),
    OBJECT_CUSTOM(1),
    OBJECT_CUSTOM(2),
    OBJECT_CUSTOM(3),
};
#define OBJECT_FIELD_COUNT ((int)(sizeof g_object_fields / sizeof g_object_fields[0]))

/* The weather, which is the game's, not a player's (SokuLib's Weather.hpp names the numbers). */
#define WEATHER_FIELD(kind, name) \
    { #name, kind, [](const GameObjectBase *) -> double { return (double)SokuLib::name; }, -1 }

static const field g_weather_fields[] = {
    WEATHER_FIELD(CHANGE_ANY, activeWeather),
    WEATHER_FIELD(CHANGE_ANY, displayedWeather),
    WEATHER_FIELD(CHANGE_ANY, displayedWeatherOrb),
    /* Not weatherCounter: Practice holds it at its top, so it only shows a crystal taking 5 off (0.5
     * on screen) and Practice putting it back, every time. */
};
#define WEATHER_FIELD_COUNT ((int)(sizeof g_weather_fields / sizeof g_weather_fields[0]))

/* Fields only one character has, in SokuLib's class for it (lib/SokuLib/src/Player.hpp). Most are the
 * timers of a spell card's lasting effect. */
#define CHARACTER_FIELD(type, kind, member) \
    { #member, kind, [](const GameObjectBase *base) -> double { \
          return (double)((const SokuLib::v2::type *)base)->member; }, (int)offsetof(SokuLib::v2::type, member) }

static const field g_reimu_fields[] = {
    CHARACTER_FIELD(PlayerReimu, CHANGE_TIMER, fantasyHeavenTimer),
    CHARACTER_FIELD(PlayerReimu, CHANGE_ANY, fantasyHeavenStacks),
};
static const field g_marisa_fields[] = { CHARACTER_FIELD(PlayerMarisa, CHANGE_TIMER, orreriesTimer) };
static const field g_sakuya_fields[] = {
    CHARACTER_FIELD(PlayerSakuya, CHANGE_TIMER, worldTimer),
    CHARACTER_FIELD(PlayerSakuya, CHANGE_TIMER, psTimer),
};
static const field g_alice_fields[] = { CHARACTER_FIELD(PlayerAlice, CHANGE_ANY, dollCount) };
static const field g_patchouli_fields[] = {
    CHARACTER_FIELD(PlayerPatchouli, CHANGE_TIMER, philStoneTimer),
    CHARACTER_FIELD(PlayerPatchouli, CHANGE_TIMER, dHardnessTimer),
};
static const field g_youmu_fields[] = { CHARACTER_FIELD(PlayerYoumu, CHANGE_TIMER, youmuCloneTimeLeft) };
static const field g_remilia_fields[] = { CHARACTER_FIELD(PlayerRemilia, CHANGE_TIMER, millVampireTimer) };
static const field g_yuyuko_fields[] = { CHARACTER_FIELD(PlayerYuyuko, CHANGE_ANY, resButterfliesUsed) };
static const field g_suika_fields[] = { CHARACTER_FIELD(PlayerSuika, CHANGE_TIMER, mppTimer) };
static const field g_udonge_fields[] = {
    CHARACTER_FIELD(PlayerUdonge, CHANGE_ANY, urFieldActive),
    CHARACTER_FIELD(PlayerUdonge, CHANGE_ANY, uvFieldActive),
    CHARACTER_FIELD(PlayerUdonge, CHANGE_ANY, elixirUsed),
    CHARACTER_FIELD(PlayerUdonge, CHANGE_TIMER, infraredMoonTimeLeft),
};
static const field g_tenshi_fields[] = {
    CHARACTER_FIELD(PlayerTenshi, CHANGE_TIMER, stateOfEnlightenmentTimeLeft),
};
static const field g_sanae_fields[] = {
    CHARACTER_FIELD(PlayerSanae, CHANGE_TIMER, kanakoTimer),
    CHARACTER_FIELD(PlayerSanae, CHANGE_TIMER, suwakoTimeLeft),
};
static const field g_suwako_fields[] = {
    CHARACTER_FIELD(PlayerSuwako, CHANGE_ANY, curseType),
    CHARACTER_FIELD(PlayerSuwako, CHANGE_ANY, punishType),
    CHARACTER_FIELD(PlayerSuwako, CHANGE_ANY, orbsSpawned),
    CHARACTER_FIELD(PlayerSuwako, CHANGE_TIMER, curseTimer),
    CHARACTER_FIELD(PlayerSuwako, CHANGE_TIMER, punishTimer),
};

#define FIELDS_OF(list) list, (int)(sizeof list / sizeof list[0])
static const struct {
    SokuLib::Character character;
    const field *fields;
    int count;
} g_character_fields[] = {
    { SokuLib::CHARACTER_REIMU, FIELDS_OF(g_reimu_fields) },
    { SokuLib::CHARACTER_MARISA, FIELDS_OF(g_marisa_fields) },
    { SokuLib::CHARACTER_SAKUYA, FIELDS_OF(g_sakuya_fields) },
    { SokuLib::CHARACTER_ALICE, FIELDS_OF(g_alice_fields) },
    { SokuLib::CHARACTER_PATCHOULI, FIELDS_OF(g_patchouli_fields) },
    { SokuLib::CHARACTER_YOUMU, FIELDS_OF(g_youmu_fields) },
    { SokuLib::CHARACTER_REMILIA, FIELDS_OF(g_remilia_fields) },
    { SokuLib::CHARACTER_YUYUKO, FIELDS_OF(g_yuyuko_fields) },
    { SokuLib::CHARACTER_SUIKA, FIELDS_OF(g_suika_fields) },
    { SokuLib::CHARACTER_REISEN, FIELDS_OF(g_udonge_fields) },
    { SokuLib::CHARACTER_TENSHI, FIELDS_OF(g_tenshi_fields) },
    { SokuLib::CHARACTER_SANAE, FIELDS_OF(g_sanae_fields) },
    { SokuLib::CHARACTER_SUWAKO, FIELDS_OF(g_suwako_fields) },
};

/* The players' values a hit or block line gives, for both players, when they changed. */
static const char *const g_hit_fields[] = {
    "hp", "redHP", "currentSpirit", "maxSpirit", "handInfo.cardGauge",
    "comboCount", "comboDamage", "comboLimit", "realLimit",
    "comboRate", "untech", "hitStop", "comboModifiers.counter", "forcedCounterHits"
};

/* The values last written for one player or object. */
typedef struct {
    int known;   /* 0 until the first line, which writes every field */
    double value[PLAYER_FIELD_COUNT];
} field_state;

/* A gauge's refill (spirit, red HP), followed to write how fast it went. */
typedef struct {
    int rising;
    double from;     /* the value it rose from */
    int frames;      /* frames since it started rising */
    int last_rise;   /* the frame (counted from the start) it last rose on */
    int rises;       /* how many frames it rose on */
} refill;

/* What a gauge's change is, to write it. */
enum gauge_change { GAUGE_QUIET, GAUGE_FALL, GAUGE_RISE_START, GAUGE_RISE_END };

/* The objects seen on the previous frame. */
typedef struct {
    void *object;
    unsigned action;
    unsigned sequence;   /* its sequence when last seen */
    int spent;           /* 1 once another bullet or grazing used it up (its collisionLimit stayed at 0) */
    int pending;         /* its collisionLimit reached 0 last frame by a bullet or grazing, not yet known to stay */
    unsigned pending_frame;
    int pending_type, pending_density, pending_graze;
    int id;          /* counted from 1 in each battle, to tell objects apart in the log */
    unsigned born;
    unsigned origin; /* when the first of its parents was born, to know which move made it */
    field_state state;
} seen_object;

/* The flags' names, by bit, as SokuLib names them (FrameData.hpp); NULL where SokuLib has none. */
static const char *const g_frame_flag_names[32] = {
    "stand", "crouch", "airborne", "down", "guardAvailable", "cancellable", "chOnHit", "superArmor",
    "extendedArmor", "guardPoint", "graze", "guarding", "grabInvincible", "meleeInvincible",
    "projectileInvincible", "invAirborne", "invMidBlow", "invLowBlow", "invShoot", "reflectionProjectile",
    "flipVelocity", "highJumpCancellable", NULL, NULL, "atkAsHit"
};
static const char *const g_attack_flag_names[32] = {
    NULL, "midHit", "lowHit", "airBlockable", "unblockable", NULL, NULL, "grab", NULL, NULL, "canCounterHit", NULL,
    NULL, NULL, NULL, "knockBack", NULL, NULL, NULL, "guardCrush", "hitsAll", "stagger", "grazable"
};

/* The frames of a move on which something holds (its hitbox is out, it may be cancelled), as spans. */
typedef struct {
    int start[SPANS_MAX], end[SPANS_MAX];
    int count;
    int open;     /* 1 while the last span runs */
} span_list;

/* A sequence a move went through, with its cancel levels (SokuLib's CharacterSequenceData). */
typedef struct {
    unsigned sequence;
    int move_lock, action_lock;
} sequence_locks;

/* A kind of object a move showed, by action and sequence, to find its pose lines. */
typedef struct {
    unsigned action, sequence;
    int started;   /* how many of the move's objects started in it (0: reached later) */
} move_object;

/* An object the player showed this frame, for the move to list. */
typedef struct {
    unsigned action, sequence;
    unsigned born, origin;
    int can_hit;
} shown_object;

/* One use of a move (an action from 5A, 300, on), counted while it runs, to write its frame data when
 * it ends. Frames are counted only while the player's animation moves on, so hitstop and time stops
 * are left out (and counted apart, as frozen). Frame 1 is the move's first frame. */
typedef struct {
    int running;
    unsigned action;
    unsigned start;           /* the game frame it started, to tell its objects from older ones */
    unsigned use;             /* counts the moves started, to tell one use of an action from the next */
    unsigned animation;       /* sequence, pose and frame in the pose, to see the animation move on */
    int frames;               /* frames counted so far, the one shown included */
    int frozen;               /* frames the animation stood still */
    int landing;              /* frames spent landing after it, counted in its recovery */
    int airborne;             /* 1 once the player was off the ground in it */
    int touched_down;         /* the frame it came back to the ground, 0 for not */
    span_list active;         /* its own attack boxes are out */
    span_list cancellable;    /* the frame flag cancellable is set */
    span_list high_jump;      /* the frame flag highJumpCancellable is set */
    span_list graze;          /* the frame flag graze is set */
    span_list melee_invincible, projectile_invincible, grab_invincible;   /* those frame flags are set */
    int object_frame;         /* the first frame one of its own objects could hit, 0 for none */
    int collision_frame;      /* the first frame it met something (hit, blocked, ...), 0 for none */
    int collision_type;       /* what it met then, a SokuLib CollisionType */
    int collision_before;     /* the player's collisionType when it started, kept from the move before */
    int card, card_cost;      /* the card it was played from, -1 for none */
    int skill_index;          /* the skill it is (SokuLib's skillIndex), -1 until seen */
    int skill_level;          /* effectiveSkillLevel of that skill then */
    sequence_locks sequences[SPANS_MAX];
    int sequence_count;
    move_object objects[MOVE_OBJECTS_MAX];
    int object_count;
    int cancelled_into;   /* 1 when it began while another move ran */
} move_tracker;

/* A move that put the opponent in hitstun or blockstun, followed until both players can act again, to
 * write its advantage: the frames the attacker is free before the defender (negative after). */
typedef struct {
    int armed;
    unsigned action;          /* the attacker's move */
    unsigned use;             /* which use of it (move_tracker.use) */
    const char *landed;       /* how: "hit", "right block" or "wrong block" */
    unsigned since;           /* the game frame the opponent went into stun */
    int late;                 /* frames after the move's first active frame it landed on, -1 unknown */
    unsigned attacker_free;   /* the game frames each could act again, 0 until then */
    unsigned defender_free;
    unsigned defender_action; /* the defender's action and hitstop on the previous frame, to see a new */
    int defender_hit_stop;    /* hit or block land (kept between moves) */
} advantage_tracker;

static FILE *g_file = NULL;
static uintptr_t g_seen[SEEN_MAX];   /* poses already written (their frame data), 0 for none */
static int g_seen_count = 0;
static int g_full_noted = 0;
static unsigned g_last_frame_count = 0;
static unsigned g_player_action[2];
static field_state g_player_state[2];
static field_state g_character_state[2];   /* of the fields only the player's character has */
static refill g_refills[2][PLAYER_FIELD_COUNT];
static double g_previous[2][PLAYER_FIELD_COUNT];   /* the players' values on the previous frame */
static field_state g_weather_state;
static seen_object g_objects[2][OBJECTS_MAX];
static seen_object g_objects_now[OBJECTS_MAX];
static shown_object g_shown[2][OBJECTS_MAX];   /* the player's objects this frame, for the move */
static int g_shown_count[2];
static int g_object_count[2];
static int g_next_object_id = 1;
static int g_counter_hittable[2];   /* the player's pose on the previous frame had chOnHit */
static int g_counter_hittable_now[2];
static move_tracker g_moves[2];

/* A card that left the hand, until a move claims it. */
typedef struct {
    int id, cost;   /* id -1 for none */
    unsigned frame;
} pending_card;

/* The hand and skill levels last seen, to write their changes. */
typedef struct {
    int known;
    int count;
    unsigned short ids[HAND_MAX], costs[HAND_MAX];
    int levels_known;
    char effective[SKILLS_MAX], skilled[SKILLS_MAX];
} hand_state;

/* Each 4-byte word of the Player during a move: its value at the start and last seen, how many
 * counted frames it changed on, and the first. Finds the values SokuLib has not named. */
typedef struct {
    unsigned first[RAW_WORDS], last[RAW_WORDS];
    unsigned short changes[RAW_WORDS], first_change[RAW_WORDS];
} raw_watch;

static pending_card g_pending_cards[2];
static hand_state g_hands[2];
static raw_watch g_raw[2];
static unsigned g_last_action[2];      /* the player's action on the previous frame, for moves */
static unsigned g_move_uses[2];        /* moves started in this battle, for move_tracker.use */
static advantage_tracker g_advantages[2];

/* 1 the first time this pose's frame data comes up. */
static int first_time(const void *frame_data) {
    uintptr_t key = (uintptr_t)frame_data;

    if (g_seen_count >= SEEN_MAX / 2) {
        if (!g_full_noted)
            fprintf(g_file, "-- too many distinct poses; no more are written\n");
        g_full_noted = 1;
        return 0;
    }
    int slot = (int)((key >> 2) % SEEN_MAX);
    for (; g_seen[slot]; slot = (slot + 1) % SEEN_MAX)
        if (g_seen[slot] == key)
            return 0;
    g_seen[slot] = key;
    g_seen_count++;
    return 1;
}

static void reset(void) {
    memset(g_seen, 0, sizeof g_seen);
    g_seen_count = 0;
    g_full_noted = 0;
    memset(g_player_action, 0xFF, sizeof g_player_action);
    memset(g_player_state, 0, sizeof g_player_state);
    memset(g_counter_hittable, 0, sizeof g_counter_hittable);
    memset(g_counter_hittable_now, 0, sizeof g_counter_hittable_now);
    memset(g_character_state, 0, sizeof g_character_state);
    memset(g_refills, 0, sizeof g_refills);
    memset(&g_weather_state, 0, sizeof g_weather_state);
    memset(g_object_count, 0, sizeof g_object_count);
    g_next_object_id = 1;
    memset(g_moves, 0, sizeof g_moves);
    memset(g_last_action, 0xFF, sizeof g_last_action);
    memset(g_move_uses, 0, sizeof g_move_uses);
    memset(g_advantages, 0, sizeof g_advantages);
    memset(g_hands, 0, sizeof g_hands);
    for (int wau = 0; wau < 2; wau++) {
        g_advantages[wau].defender_action = 0xFFFF;
        g_pending_cards[wau].id = -1;
    }
}

static int open_file(void) {
    char path[MAX_PATH + 32];

    if (g_file)
        return 1;
    format_text(path, "%sproperties.log", g_dir);
    g_file = fopen(path, "w");
    if (!g_file)
        return 0;
    fprintf(g_file, "Property probe. Frames are game frames; names are SokuLib's (lib/SokuLib/src). "
                    "See debug/property_probe/README.txt.\n");
    return 1;
}

/* Follows a gauge: a fall, the start of a refill, and its end, once it has fallen or stayed still
 * for GAUGE_IDLE frames. Frames it stays still on within a refill are counted in it, so the rate is
 * the amount over the frames, and how many of them it rose on says how often it ticks. */
static int follow_gauge(double before, double now, refill *gauge) {
    if (now < before) {
        int ended = gauge->rising;

        gauge->rising = 0;
        return ended ? GAUGE_RISE_END : GAUGE_FALL;
    }
    if (now > before) {
        if (!gauge->rising) {
            gauge->rising = 1;
            gauge->from = before;
            gauge->frames = gauge->last_rise = gauge->rises = 1;
            return GAUGE_RISE_START;
        }
        gauge->frames++;
        gauge->last_rise = gauge->frames;
        gauge->rises++;
        return GAUGE_QUIET;
    }
    if (!gauge->rising)
        return GAUGE_QUIET;
    gauge->frames++;
    if (gauge->frames - gauge->last_rise < GAUGE_IDLE)
        return GAUGE_QUIET;
    gauge->rising = 0;
    return GAUGE_RISE_END;
}

/* Writes a refill that has ended: how much, over how many frames, and how many it rose on. */
static void write_refill(const refill *gauge, double top) {
    fprintf(g_file, " (refilled %+g to %g in %d frames, rising on %d", top - gauge->from, top, gauge->last_rise,
            gauge->rises);
    if (gauge->last_rise > 0)
        fprintf(g_file, ", %.2f a frame", (top - gauge->from) / gauge->last_rise);
    fputc(')', g_file);
}

/* Whether a change of a field that is not a gauge is written, by its kind. */
static int worth_writing(int kind, double before, double now) {
    if (kind == CHANGE_TIMER)
        return now != before && (before == 0 || now == 0 || fabs(now - before) > 1);
    return now != before;
}

/* Writes the fields of base that changed since state, each by its kind, on one line after start, and
 * keeps the new values in state. A state not yet known has every field written. Gauges need refills,
 * one for each field; without (NULL) a gauge is written as any value. */
static void write_changes(const char *start, const field *fields, int count, const GameObjectBase *base,
                          field_state *state, refill *refills) {
    int written = 0;

    for (int wau = 0; wau < count; wau++) {
        double now = fields[wau].read(base);
        double before = state->value[wau];
        int gauge = GAUGE_QUIET, show;

        if (!state->known)
            show = 1;
        else if (fields[wau].kind == CHANGE_GAUGE && refills)
            show = (gauge = follow_gauge(before, now, &refills[wau])) != GAUGE_QUIET;
        else
            show = worth_writing(fields[wau].kind, before, now);
        state->value[wau] = now;
        if (!show)
            continue;
        fprintf(g_file, "%s ", written ? "," : start);
        if (!state->known)
            fprintf(g_file, "%s %g", fields[wau].name, now);
        else if (now == before)
            fprintf(g_file, "%s stopped at %g", fields[wau].name, now);
        else
            fprintf(g_file, "%s %g>%g", fields[wau].name, before, now);
        if (gauge == GAUGE_RISE_END)
            write_refill(&refills[wau], now < before ? before : now);
        written = 1;
    }
    if (written)
        fputc('\n', g_file);
    state->known = 1;
}

static void write_flags(const char *label, unsigned value, const char *const names[32]) {
    fprintf(g_file, " %s", label);
    if (!value) {
        fprintf(g_file, " none");
        return;
    }
    for (unsigned bit = 0; bit < 32; bit++) {
        if (!(value & (1u << bit)))
            continue;
        if (names[bit])
            fprintf(g_file, " %s", names[bit]);
        else
            fprintf(g_file, " bit%u", bit);
    }
}

static void write_box_list(const char *label, const SokuLib::Vector<SokuLib::Box> &boxes) {
    if (!boxes.size())
        return;
    fprintf(g_file, ", %s", label);
    for (const SokuLib::Box &box : boxes)
        fprintf(g_file, " %d,%d,%d,%d", box.left, box.top, box.right, box.bottom);
}

/* A pose's boxes from its pattern data, as left,top,right,bottom from the object's position: the
 * collision box (yellow, pushes characters apart), hurt boxes (green, cyan when chOnHit is among the
 * frame flags), and attack boxes (red, the hitboxes). */
static void write_boxes(const CharacterFrameData *data) {
    if (!data->collisionBox && !data->hurtBoxes.size() && !data->attackBoxes.size() && !data->extraBoxes.size())
        return;
    fprintf(g_file, "    boxes:");
    if (data->collisionBox)
        fprintf(g_file, " collision %d,%d,%d,%d", data->collisionBox->left, data->collisionBox->top,
                data->collisionBox->right, data->collisionBox->bottom);
    else
        fprintf(g_file, " no collision");
    write_box_list("hurt", data->hurtBoxes);
    write_box_list("attack", data->attackBoxes);
    if (data->extraBoxes.size())
        fprintf(g_file, ", %u extra", (unsigned)data->extraBoxes.size());
    fputc('\n', g_file);
}

/* The properties of the pose base shows, the first time it is shown in this battle: its timing and
 * flags, its image, its boxes and, when it can hit, its attack. */
static void write_pose(unsigned frame, int side, const char *who, const GameObjectBase *base) {
    CharacterFrameData *data = base->gameData.frameData;

    if (!data || !first_time(data))
        return;
    fprintf(g_file, "%u P%d %s pose action %u seq %u pose %u: duration %d, image %d,", frame, side + 1, who,
            base->frameState.actionId, base->frameState.sequenceId, base->frameState.poseId, data->duration,
            data->texIndex);
    write_flags("frameFlags", data->frameFlags.value, g_frame_flag_names);
    fputc('\n', g_file);
    write_boxes(data);
    if (!data->damage && !data->spiritdamage && !data->attackFlags.value && !data->attackBoxes.size())
        return;
    fprintf(g_file,
            "    attack: damage %d ratio %d chipdamage %d spiritdamage %d untech %d power %d limit %d, "
            "onHitPStun %d onHitEStun %d onBlockPStun %d onBlockEStun %d, onHitCardGain %d onBlockCardGain %d, "
            "onAirHitSet %d onGroundHitSet %d, onHitSpeed %g,%g, onHitSFX %d onHitFX %d, attackType %u "
            "comboFlags %02X, extra %d,%d %d,%d %d,%d, unknownA0 %d A2 %d A4 %d, %u attack boxes,",
            data->damage, data->ratio, data->chipdamage, data->spiritdamage, data->untech, data->power, data->limit,
            data->onHitPStun, data->onHitEStun, data->onBlockPStun, data->onBlockEStun, data->onHitCardGain,
            data->onBlockCardGain, data->onAirHitSet, data->onGroundHitSet, data->onHitSpeed.x, data->onHitSpeed.y,
            data->onHitSFX, data->onHitFX, (unsigned)data->attackType, (unsigned)data->comboFlags,
            data->extra1.x, data->extra1.y, data->extra2.x, data->extra2.y, data->extra3.x, data->extra3.y,
            data->unknownA0, data->unknownA2, data->unknownA4, (unsigned)data->attackBoxes.size());
    write_flags("attackFlags", data->attackFlags.value, g_attack_flag_names);
    fputc('\n', g_file);
}

/* SokuLib's CollisionType names: how the object last met something (GameObject.hpp). */
static const char *collision_name(int type) {
    static const char *const names[] = {
        "NONE", "HIT", "BLOCKED", "INVUL", "BULLET_COLLIDE_HIGH_DENSITY", "5", "GRAZED", "ARMORED",
        "BULLET_COLLIDE_SAME_DENSITY"
    };

    return type >= 0 && type < (int)(sizeof names / sizeof names[0]) ? names[type] : "unknown";
}

/* An object's last written value of the field of that name. */
static double object_value(const seen_object *object, const char *name) {
    for (int wau = 0; wau < OBJECT_FIELD_COUNT; wau++)
        if (!strcmp(g_object_fields[wau].name, name))
            return object->state.value[wau];
    return 0;
}

/* 1 if a pose's data gives it a hitbox. */
static int can_hit(const GameObjectBase *base) {
    return base->gameData.frameData && base->gameData.frameData->attackBoxes.size() > 0;
}

/* Writes the player's objects' changes; returns the frame the newest of them with a hitbox out
 * appeared, -1 for none. */
/* An object gone: how long it lasted and how it last met something. The meeting that erases it is
 * counted on the frame it goes, after the probe last saw it, so a bullet erased by a same-tier one or by
 * grazing gives its count plus that last one: its density number, or its graze resistance. */
/* The kinds of object the other side had out (this frame or the last, by the order the sides are probed),
 * one of which erased the bullet. */
static void write_rivals(int other) {
    int written = 0;

    for (int wau = 0; wau < g_shown_count[other]; wau++) {
        const shown_object *shown = &g_shown[other][wau];
        int repeated = 0;

        for (int j = 0; j < wau; j++)
            if (g_shown[other][j].action == shown->action && g_shown[other][j].sequence == shown->sequence)
                repeated = 1;
        if (repeated)
            continue;
        if (!written++)
            fprintf(g_file, "; P%d's objects out:", other + 1);
        else
            fputc(',', g_file);
        fprintf(g_file, " %u seq %u", shown->action, shown->sequence);
    }
}

/* How another bullet or grazing used an object up, from its collisionType then: a same-tier bullet after
 * as many contacts as its density number, grazing after as many frames as its graze resistance, or a
 * higher-tier bullet at once. Writes nothing for any other way. */
static void write_used_up(int side, int type, int density_number, int graze_resistance) {
    if (type == GameObjectBase::COLLISION_TYPE_BULLET_COLLIDE_SAME_DENSITY)
        fprintf(g_file, "; erased by a same-tier bullet: density number %d", density_number);
    else if (type == GameObjectBase::COLLISION_TYPE_GRAZED)
        fprintf(g_file, "; grazed out: graze resistance %d frames", graze_resistance);
    else if (type == GameObjectBase::COLLISION_TYPE_BULLET_COLLIDE_HIGH_DENSITY)
        fprintf(g_file, "; erased by a higher-tier bullet");
    else
        return;
    if (type != GameObjectBase::COLLISION_TYPE_GRAZED)
        write_rivals(1 - side);
}

static void write_used_up_line(int side, const seen_object *object) {
    fprintf(g_file, "%u P%d object #%d action %u seq %u used up after %u frames", object->pending_frame, side + 1,
            object->id, object->action, object->sequence, object->pending_frame - object->born);
    write_used_up(side, object->pending_type, object->pending_density, object->pending_graze);
    /* Contacts of the other kind leave the limit lowered (Border: three same-tier contacts, then 0 on its
     * first graze frame, though its graze resistance is 10), so the count is not its number then. */
    int contacts = object->pending_density - 1, grazes = object->pending_graze;
    if (object->pending_type == GameObjectBase::COLLISION_TYPE_GRAZED && contacts > 0)
        fprintf(g_file, " (after %d bullet contact(s): not its graze resistance)", contacts);
    else if (object->pending_type == GameObjectBase::COLLISION_TYPE_BULLET_COLLIDE_SAME_DENSITY && grazes > 0)
        fprintf(g_file, " (after %d graze frame(s): not its density number)", grazes);
    fputc('\n', g_file);
}

/* An object is used up when another bullet or grazing brings its collisionLimit to 0 and it stays there,
 * though the object may stay on screen a while (Reimu's Cautionary Border). Each contact or graze lowers
 * the limit for a frame and the game puts it back unless the object is used up, so a 0 is held for a
 * frame before it counts. The counts are read as it reaches 0, as grazing goes on counting after; the
 * contact that used it up is counted a frame later, the graze the same frame. */
static void check_used_up(int side, unsigned frame, seen_object *now, double limit_before) {
    int limit = (int)object_value(now, "collisionLimit");

    if (now->pending) {
        now->pending = 0;
        if (limit == 0) {
            write_used_up_line(side, now);
            now->spent = 1;
        }
        return;
    }
    if (now->spent || limit_before <= 0 || limit != 0)
        return;
    int type = (int)object_value(now, "collisionType");
    if (type != GameObjectBase::COLLISION_TYPE_BULLET_COLLIDE_SAME_DENSITY
        && type != GameObjectBase::COLLISION_TYPE_BULLET_COLLIDE_HIGH_DENSITY
        && type != GameObjectBase::COLLISION_TYPE_GRAZED)
        return;   /* spent on a hit, or by its own code */
    now->pending = 1;
    now->pending_frame = frame;
    now->pending_type = type;
    now->pending_density = (int)object_value(now, "otherProjectileHit") + 1;
    now->pending_graze = (int)object_value(now, "grazeCounter");
}

static void write_gone(int side, unsigned frame, const seen_object *old) {
    if (old->pending)
        write_used_up_line(side, old);   /* went the frame after its limit reached 0 */
    int type = (int)object_value(old, "collisionType");
    int contacts = (int)object_value(old, "otherProjectileHit"), grazes = (int)object_value(old, "grazeCounter");

    fprintf(g_file, "%u P%d object #%d action %u seq %u gone after %u frames: last collisionType %s, "
                    "otherProjectileHit %d, grazeCounter %d", frame, side + 1, old->id, old->action, old->sequence,
            frame - old->born, collision_name(type), contacts, grazes);
    /* Gone before the probe saw it used up: its last contact or graze frame is counted as it goes. */
    if (old->spent || old->pending)
        fprintf(g_file, "; used up earlier");
    else
        write_used_up(side, type, contacts + 1, grazes + 1);
    fputc('\n', g_file);
}

/* When the parent of a new object was itself made, if it is one of the side's objects (seen last frame,
 * or already this frame), so that a bullet's child counts as made by the bullet's move. The pointers
 * are only compared. */
static unsigned origin_of(int side, int now_count, const GameObject *object, unsigned frame) {
    const void *parent = object->parentB ? (const void *)object->parentB : (const void *)object->parentObject;

    if (!parent)
        return frame;
    for (int wau = 0; wau < now_count; wau++)
        if (g_objects_now[wau].object == parent)
            return g_objects_now[wau].origin;
    for (int wau = 0; wau < g_object_count[side]; wau++)
        if (g_objects[side][wau].object == parent)
            return g_objects[side][wau].origin;
    return frame;
}

static void probe_objects(int side, unsigned frame, Player *player) {
    int now_count = 0;

    for (auto object : player->objectList->getList()) {
        const seen_object *before = NULL;
        char start[128];

        if (!object)
            continue;
        for (int wau = 0; wau < g_object_count[side]; wau++)
            if (g_objects[side][wau].object == object && g_objects[side][wau].action == object->frameState.actionId)
                before = &g_objects[side][wau];
        if (now_count >= OBJECTS_MAX)
            break;
        seen_object *now = &g_objects_now[now_count++];
        if (before) {
            *now = *before;
        } else {
            memset(now, 0, sizeof *now);
            now->object = object;
            now->action = object->frameState.actionId;
            now->id = g_next_object_id++;
            now->born = frame;
            now->origin = origin_of(side, now_count - 1, object, frame);
        }
        now->sequence = object->frameState.sequenceId;
        format_text(start, "%u P%d object #%d%s action %u seq %u pose %u:", frame, side + 1, now->id,
                    before ? "" : " new", object->frameState.actionId, object->frameState.sequenceId,
                    object->frameState.poseId);
        double limit_before = before ? object_value(now, "collisionLimit") : 0;
        write_changes(start, g_object_fields, OBJECT_FIELD_COUNT, object, &now->state, NULL);
        check_used_up(side, frame, now, limit_before);
        shown_object *shown = &g_shown[side][g_shown_count[side]++];
        shown->action = object->frameState.actionId;
        shown->sequence = object->frameState.sequenceId;
        shown->born = now->born;
        shown->origin = now->origin;
        shown->can_hit = can_hit(object);
        write_pose(frame, side, "object", object);
    }
    for (int wau = 0; wau < g_object_count[side]; wau++) {
        const seen_object *old = &g_objects[side][wau];
        int still = 0;

        for (int j = 0; j < now_count; j++)
            if (g_objects_now[j].object == old->object && g_objects_now[j].action == old->action)
                still = 1;
        if (!still)
            write_gone(side, frame, old);
    }
    memcpy(g_objects[side], g_objects_now, sizeof(seen_object) * (size_t)now_count);
    g_object_count[side] = now_count;
}

static unsigned animation_of(const Player *player) {
    return ((unsigned)player->frameState.sequenceId << 24) ^ ((unsigned)player->frameState.poseId << 12)
         ^ player->frameState.poseFrame;
}

static int is_landing(unsigned action) {
    return action == SokuLib::ACTION_LANDING || action == SokuLib::ACTION_HARDLAND;
}

/* Adds this frame to the spans when it holds. */
static void note_span(span_list *spans, int frame, int holds) {
    if (!holds) {
        spans->open = 0;
    } else if (spans->open) {
        spans->end[spans->count - 1] = frame;
    } else if (spans->count < SPANS_MAX) {
        spans->start[spans->count] = frame;
        spans->end[spans->count] = frame;
        spans->count++;
        spans->open = 1;
    }
}

static int span_frames(const span_list *spans) {
    int total = 0;

    for (int wau = 0; wau < spans->count; wau++)
        total += spans->end[wau] - spans->start[wau] + 1;
    return total;
}

static void write_spans(const char *label, const span_list *spans) {
    fprintf(g_file, "; %s", label);
    if (!spans->count)
        fprintf(g_file, " never");
    for (int wau = 0; wau < spans->count; wau++)
        fprintf(g_file, " %d-%d", spans->start[wau], spans->end[wau]);
}

/* The frame data of a move that has ended, by its own hitboxes; by its objects' when it has none. Then
 * what it could be cancelled on, and how it ended. */
static void write_move(int side, unsigned frame, const move_tracker *move, unsigned next_action) {
    const span_list *active = &move->active;

    fprintf(g_file, "%u P%d move action %u: ", frame, side + 1, move->action);
    if (active->count) {
        int first = active->start[0], last = active->end[active->count - 1];

        fprintf(g_file, "startup %d (first active frame %d), active %d, recovery %d", first - 1, first,
                span_frames(active), move->frames - last);
    } else if (move->object_frame) {
        fprintf(g_file, "no hitbox of its own; an object's hitbox from frame %d (startup %d), recovery %d after it",
                move->object_frame, move->object_frame - 1, move->frames - move->object_frame);
    } else {
        fprintf(g_file, "no hitbox");
    }
    fprintf(g_file, "; %d frames in all", move->frames);
    if (move->landing)
        fprintf(g_file, ", %d of them landing", move->landing);
    if (move->touched_down)
        fprintf(g_file, ", on the ground from frame %d", move->touched_down);
    if (move->frozen)
        fprintf(g_file, ", and %d frozen frames not counted", move->frozen);
    if (active->count > 1)
        write_spans("active frames", active);
    if (active->count && move->object_frame)
        fprintf(g_file, "; an object's hitbox from frame %d", move->object_frame);
    write_spans("cancellable", &move->cancellable);
    write_spans("highJumpCancellable", &move->high_jump);
    write_spans("graze", &move->graze);
    write_spans("meleeInvincible", &move->melee_invincible);
    write_spans("projectileInvincible", &move->projectile_invincible);
    write_spans("grabInvincible", &move->grab_invincible);
    for (int wau = 0; wau < move->sequence_count; wau++)
        fprintf(g_file, "%s seq %u moveLock %d actionLock %d", wau ? "," : "; locks:", move->sequences[wau].sequence,
                move->sequences[wau].move_lock, move->sequences[wau].action_lock);
    for (int wau = 0; wau < move->object_count; wau++) {
        const move_object *kind = &move->objects[wau];

        fprintf(g_file, "%s %u seq %u", wau ? "," : "; objects", kind->action, kind->sequence);
        if (kind->started)
            fprintf(g_file, " x%d", kind->started);
    }
    if (move->card >= 0)
        fprintf(g_file, "; card %d (cost %d)", move->card, move->card_cost);
    if (move->skill_index >= 0)
        fprintf(g_file, "; skillIndex %d at effectiveSkillLevel %d", move->skill_index, move->skill_level);
    if (move->collision_frame)
        fprintf(g_file, "; first met something on frame %d (%s)", move->collision_frame,
                collision_name(move->collision_type));
    else
        fprintf(g_file, "; met nothing");
    fprintf(g_file, "; %s action %u after frame %d\n",
            next_action >= SokuLib::ACTION_5A ? "cancelled into" : "then", next_action, move->frames);
}

/* Notes the sequence the move is in, with its cancel levels, the first time the move shows it. */
static void note_sequence(move_tracker *move, const Player *player) {
    const SokuLib::v2::CharacterSequenceData *data = player->gameData.sequenceData;
    unsigned sequence = player->frameState.sequenceId;

    if (!data || move->sequence_count >= SPANS_MAX)
        return;
    for (int wau = 0; wau < move->sequence_count; wau++)
        if (move->sequences[wau].sequence == sequence)
            return;
    move->sequences[move->sequence_count].sequence = sequence;
    move->sequences[move->sequence_count].move_lock = data->moveLock;
    move->sequences[move->sequence_count].action_lock = data->actionLock;
    move->sequence_count++;
}

static void raw_begin(int side, const Player *player) {
    raw_watch *raw = &g_raw[side];
    const void *bytes = player;   /* its raw words, vtable pointer included: only compared, never used */

    memcpy(raw->first, bytes, sizeof raw->first);
    memcpy(raw->last, bytes, sizeof raw->last);
    memset(raw->changes, 0, sizeof raw->changes);
    memset(raw->first_change, 0, sizeof raw->first_change);
}

static void raw_note(int side, const Player *player, int move_frame) {
    raw_watch *raw = &g_raw[side];
    const unsigned *words = (const unsigned *)player;

    for (size_t wau = 0; wau < RAW_WORDS; wau++) {
        if (words[wau] == raw->last[wau])
            continue;
        if (!raw->changes[wau])
            raw->first_change[wau] = (unsigned short)move_frame;
        if (raw->changes[wau] < 0xFFFF)
            raw->changes[wau]++;
        raw->last[wau] = words[wau];
    }
}

/* 1 for the Player's words that only follow the drawing and the animation: everything before hp (the
 * sprite's vertices, position and speed, the animation state, pointers to the pose data, all named in
 * SokuLib) and the boxes placed in the world (boxData). They change with every pose and hide the
 * values worth finding. */
static int raw_skipped(size_t offset) {
    size_t boxes = offsetof(Player, boxData);

    return offset < offsetof(Player, hp) || (offset >= boxes && offset < boxes + sizeof(((Player *)0)->boxData));
}

/* The SokuLib name of the player field that starts at this offset, NULL for none. */
static const char *raw_name(size_t offset) {
    for (int wau = 0; wau < PLAYER_FIELD_COUNT; wau++)
        if (g_player_fields[wau].offset == (int)offset)
            return g_player_fields[wau].name;
    return NULL;
}

/* A word's value: hex, then as an int when it is a small one, else as a float when it reads as one,
 * else as two shorts. */
static void write_word(unsigned word) {
    float as_float;

    memcpy(&as_float, &word, sizeof as_float);
    fprintf(g_file, "%08X", word);
    if ((int)word > -1000000 && (int)word < 1000000)
        fprintf(g_file, " (%d)", (int)word);
    else if (fabsf(as_float) >= 0.01f && fabsf(as_float) < 1e7f)
        fprintf(g_file, " (%g)", as_float);
    else
        fprintf(g_file, " (%d,%d)", (short)(word & 0xFFFF), (short)(word >> 16));
}

/* The Player's words that changed during the move, as offsets into it, with SokuLib's name where a
 * logged field starts there (Player.hpp names more by offset), the value at the start and the end, how
 * many frames it changed on and the first. Words that copy the drawing (raw_skipped), and words that
 * changed on most frames (position, timers), are only counted. */
static void write_raw(int side, int frames) {
    const raw_watch *raw = &g_raw[side];
    int busy = 0, written = 0;

    for (size_t wau = 0; wau < RAW_WORDS; wau++) {
        if (!raw->changes[wau])
            continue;
        if (raw_skipped(wau * 4) || (raw->changes[wau] > 4 && raw->changes[wau] * 2 > frames)) {
            busy++;
            continue;
        }
        const char *name = raw_name(wau * 4);
        fprintf(g_file, "%s +0x%03X %s ", written ? "," : "    raw:", (unsigned)(wau * 4), name ? name : "unnamed");
        write_word(raw->first[wau]);
        fputc('>', g_file);
        write_word(raw->last[wau]);
        fprintf(g_file, " %u time%s from frame %u", (unsigned)raw->changes[wau], raw->changes[wau] == 1 ? "" : "s",
                (unsigned)raw->first_change[wau]);
        written = 1;
    }
    if (written || busy)
        fprintf(g_file, "%s%d words of drawing and animation or changed on most frames, left out\n",
                written ? "; " : "    raw: ", busy);
}

/* Gives the move the card that left the hand as it started. A card that left after the start is only
 * claimed once CARD_WINDOW frames have passed, so that when the move is cancelled into the card's own
 * move, that move takes it first. */
static void claim_card(int side, unsigned frame, move_tracker *move, int at_start) {
    pending_card *pending = &g_pending_cards[side];

    if (pending->id < 0 || move->card >= 0)
        return;
    if (at_start ? pending->frame + CARD_WINDOW < move->start
                 : (pending->frame < move->start || frame < pending->frame + CARD_WINDOW))
        return;
    move->card = pending->id;
    move->card_cost = pending->cost;
    pending->id = -1;
}

/* Lists the kinds of object the move's own objects show this frame, counting the ones that start in
 * each. Its own are those made since it began, with their children; when it cancelled another move,
 * those made on its first frame are the other move's (a bullet move becomes cancellable as it fires,
 * so a bullet made on the frame of a cancel is the cancelled move's). Returns 1 when one of them can
 * hit. */
static int note_objects(int side, unsigned frame, move_tracker *move) {
    int hitting = 0;

    for (int wau = 0; wau < g_shown_count[side]; wau++) {
        const shown_object *shown = &g_shown[side][wau];
        move_object *kind = NULL;

        if (shown->origin < move->start || (move->cancelled_into && shown->origin == move->start))
            continue;
        hitting |= shown->can_hit;
        for (int j = 0; j < move->object_count && !kind; j++)
            if (move->objects[j].action == shown->action && move->objects[j].sequence == shown->sequence)
                kind = &move->objects[j];
        if (!kind) {
            if (move->object_count >= MOVE_OBJECTS_MAX)
                continue;
            kind = &move->objects[move->object_count++];
            kind->action = shown->action;
            kind->sequence = shown->sequence;
            kind->started = 0;
        }
        if (shown->born == frame)
            kind->started++;
    }
    return hitting;
}

/* 1 when the running move's action starts over without changing (a 2A pressed again): its animation
 * is back at its very start, sequence 0, pose 0, its first frame, having been elsewhere. */
static int restarts(const move_tracker *move, const Player *player, unsigned animation) {
    return move->running && player->frameState.actionId == move->action && move->frames > 1
        && animation != move->animation && player->frameState.sequenceId == 0 && player->frameState.poseId == 0
        && player->frameState.poseFrame == 0;
}

/* Follows the player's move: starts it with an action from 5A on, counts its frames, hitboxes and
 * cancel flags, and writes its frame data when another action takes over (landing after it is still
 * part of it). */
static void track_move(int side, unsigned frame, const Player *player) {
    move_tracker *move = &g_moves[side];
    unsigned action = player->frameState.actionId;
    unsigned animation = animation_of(player);
    int restarted = restarts(move, player, animation);
    int started = action != g_last_action[side] || restarted;

    g_last_action[side] = action;
    int cancelled = 0;
    if (move->running && ((action != move->action && !is_landing(action)) || restarted)) {
        note_objects(side, frame, move);
        cancelled = 1;
        write_move(side, frame, move, action);
        write_raw(side, move->frames);
        move->running = 0;
    }
    if (!move->running) {
        if (action < SokuLib::ACTION_5A || !started)
            return;
        memset(move, 0, sizeof *move);
        move->running = 1;
        move->action = action;
        move->start = frame;
        move->use = ++g_move_uses[side];
        move->card = -1;
        move->skill_index = -1;
        move->collision_before = (int)player->collisionType;
        move->cancelled_into = cancelled;
        claim_card(side, frame, move, 1);
        raw_begin(side, player);
    }
    int objects_hit = note_objects(side, frame, move);
    if (move->frames && animation == move->animation) {
        move->frozen++;
        return;
    }
    move->animation = animation;
    move->frames++;
    if (player->position.y > 0)
        move->airborne = 1;
    else if (move->airborne && !move->touched_down)
        move->touched_down = move->frames;
    if (is_landing(action))
        move->landing++;
    else
        note_sequence(move, player);

    const CharacterFrameData *data = player->gameData.frameData;
    note_span(&move->active, move->frames, can_hit(player));
    note_span(&move->cancellable, move->frames, data && data->frameFlags.cancellable);
    note_span(&move->high_jump, move->frames, data && data->frameFlags.highJumpCancellable);
    note_span(&move->graze, move->frames, data && data->frameFlags.graze);
    note_span(&move->melee_invincible, move->frames, data && data->frameFlags.meleeInvincible);
    note_span(&move->projectile_invincible, move->frames, data && data->frameFlags.projectileInvincible);
    note_span(&move->grab_invincible, move->frames, data && data->frameFlags.grabInvincible);
    if (objects_hit && !move->object_frame)
        move->object_frame = move->frames;
    if (!move->collision_frame && player->collisionType != GameObjectBase::COLLISION_TYPE_NONE
        && (int)player->collisionType != move->collision_before) {
        move->collision_frame = move->frames;
        move->collision_type = (int)player->collisionType;
    }
    int skill = player->skillIndex;
    if (move->skill_index < 0 && skill >= 0 && skill < SKILLS_MAX) {
        move->skill_index = skill;
        move->skill_level = player->effectiveSkillLevel[skill];
    }
    claim_card(side, frame, move, 0);
    raw_note(side, player, move->frames);
}

/* Writes the cards drawn and the cards that left the hand (with the action then), and keeps the one
 * that left for the move it starts. Hands are matched card by card, so a reordered hand writes nothing. */
static void track_hand(int side, unsigned frame, const Player *player) {
    hand_state *hand = &g_hands[side];
    const SokuLib::Deque<SokuLib::Card> &cards = player->handInfo.hand;
    unsigned short ids[HAND_MAX] = {0}, costs[HAND_MAX] = {0};
    int count = cards.size() < HAND_MAX ? (int)cards.size() : HAND_MAX;
    int gone[HAND_MAX];

    for (int wau = 0; wau < count; wau++) {
        ids[wau] = cards[wau].id;
        costs[wau] = cards[wau].cost;
    }
    if (hand->known && (count != hand->count || memcmp(ids, hand->ids, sizeof ids))) {
        for (int wau = 0; wau < hand->count; wau++)
            gone[wau] = 1;
        for (int j = 0; j < count; j++) {
            int found = 0;

            for (int wau = 0; wau < hand->count && !found; wau++)
                if (gone[wau] && hand->ids[wau] == ids[j]) {
                    gone[wau] = 0;
                    found = 1;
                }
            if (!found)
                fprintf(g_file, "%u P%d card %u drawn\n", frame, side + 1, ids[j]);
        }
        for (int wau = 0; wau < hand->count; wau++) {
            if (!gone[wau])
                continue;
            fprintf(g_file, "%u P%d card %u (cost %u) left the hand in action %u\n", frame, side + 1, hand->ids[wau],
                    hand->costs[wau], player->frameState.actionId);
            g_pending_cards[side].id = hand->ids[wau];
            g_pending_cards[side].cost = hand->costs[wau];
            g_pending_cards[side].frame = frame;
        }
    }
    hand->known = 1;
    hand->count = count;
    memcpy(hand->ids, ids, sizeof ids);
    memcpy(hand->costs, costs, sizeof costs);
}

/* Writes the skill levels that changed, by skill (all of them, the first time in a battle). */
static void track_skill_levels(int side, unsigned frame, const Player *player) {
    hand_state *hand = &g_hands[side];
    int written = 0;

    for (int wau = 0; wau < SKILLS_MAX; wau++) {
        char effective = player->effectiveSkillLevel[wau], skilled = player->skilledSkillLevel[wau];

        if (hand->levels_known && effective == hand->effective[wau] && skilled == hand->skilled[wau])
            continue;
        if (!written)
            fprintf(g_file, "%u P%d skill levels, effectiveSkillLevel/skilledSkillLevel by skill:", frame, side + 1);
        if (hand->levels_known)
            fprintf(g_file, "%s [%d] %d/%d>%d/%d", written ? "," : "", wau, hand->effective[wau],
                    hand->skilled[wau], effective, skilled);
        else
            fprintf(g_file, "%s [%d] %d/%d", written ? "," : "", wau, effective, skilled);
        hand->effective[wau] = effective;
        hand->skilled[wau] = skilled;
        written = 1;
    }
    if (written)
        fputc('\n', g_file);
    hand->levels_known = 1;
}

/* Free: standing, crouching, walking, jumping or falling (actions 0 to 9), so able to act. */
static int is_free(unsigned action) {
    return action <= SokuLib::ACTION_FALLING;
}

static int is_jump(unsigned action) {
    return action >= SokuLib::ACTION_NEUTRAL_JUMP && action <= SokuLib::ACTION_BACKWARD_JUMP;
}

static int is_blockstun(unsigned action) {
    return action >= SokuLib::ACTION_RIGHTBLOCK_HIGH_SMALL_BLOCKSTUN
        && action <= SokuLib::ACTION_WRONGBLOCK_LOW_HUGE_BLOCKSTUN;
}

/* A guard crushed (an orb broken by blocking), on the ground or in the air. */
static int is_crush(unsigned action) {
    return action == SokuLib::ACTION_GROUND_CRUSHED || action == SokuLib::ACTION_AIR_CRUSHED;
}

/* How a hit landed, by the defender's action: a right block is the way the attack wanted (high or low),
 * a wrong block the other way. */
static const char *landing_kind(unsigned action) {
    if (is_crush(action))
        return "crush";
    if (!is_blockstun(action))
        return "hit";
    return action <= SokuLib::ACTION_AIR_GUARD ? "right block" : "wrong block";
}

static int is_hitstun(unsigned action) {
    return action >= SokuLib::ACTION_STAND_GROUND_HIT_SMALL_HITSTUN && action < SokuLib::ACTION_GRABBED;
}

/* Knocked down or teching: the defender gets up on its own timing, so a hit has no advantage to give. */
static int is_down(unsigned action) {
    return action == SokuLib::ACTION_KNOCKED_DOWN || action == SokuLib::ACTION_KNOCKED_DOWN_STATIC
        || (action >= SokuLib::ACTION_FORWARD_AIRTECH && action <= SokuLib::ACTION_NEUTRAL_TECH);
}

/* Writes the advantage, or why there is none, and stops following it. */
static void write_advantage(int side, unsigned frame, advantage_tracker *advantage, const char *not_measured,
                            unsigned other_action) {
    fprintf(g_file, "%u P%d advantage of action %u on %s: ", frame, side + 1, advantage->action,
            advantage->landed);
    advantage->armed = 0;
    if (not_measured) {
        fprintf(g_file, "not measured, %s action %u\n", not_measured, other_action);
        return;
    }
    int measured = (int)advantage->defender_free - (int)advantage->attacker_free;
    fprintf(g_file, "%+d (P%d free on frame %u, P%d on frame %u)", measured, side + 1, advantage->attacker_free,
            2 - side, advantage->defender_free);
    if (advantage->late >= 0)
        fprintf(g_file, "; landed %d frame%s after its first active frame, so %+d on that frame", advantage->late,
                advantage->late == 1 ? "" : "s", measured - advantage->late);
    fputc('\n', g_file);
}

/* 1 on the frame a hit or block lands on the defender: they go into stun, or their hitstop starts. */
static int lands(advantage_tracker *advantage, const Player *opponent) {
    unsigned defender = opponent->frameState.actionId;
    int stunned = is_hitstun(defender) || is_blockstun(defender) || is_crush(defender);
    int landed = stunned && (defender != advantage->defender_action
                             || opponent->hitStop > advantage->defender_hit_stop);

    advantage->defender_action = defender;
    advantage->defender_hit_stop = opponent->hitStop;
    return landed;
}

static int player_field_index(const char *name) {
    for (int wau = 0; wau < PLAYER_FIELD_COUNT; wau++)
        if (!strcmp(g_player_fields[wau].name, name))
            return wau;
    return -1;
}

/* Whether the player's combo values changed since the previous frame, as a real hit changes them. */
static int combo_moved(int side, const Player *player) {
    static const char *const names[] = {"comboCount", "comboDamage", "comboLimit", "comboRate"};

    for (size_t wau = 0; wau < sizeof names / sizeof names[0]; wau++) {
        int index = player_field_index(names[wau]);
        if (index >= 0 && g_player_fields[index].read(player) != g_previous[side][index])
            return 1;
    }
    return 0;
}

/* One line for a hit or block that lands: the attacker's action and move, and what it changed of both
 * players' values (damage as hp, red HP, limit, rate, card gauge gained, spirit lost on block, ...),
 * against the previous frame. */
static const char *facing_name(const GameObjectBase *base) {
    return base->direction < 0 ? "left" : "right";
}

/* The boxes the game keeps for that frame (boxData), which look placed and turned to the facing. */
static void write_world_boxes(const char *label, const SokuLib::Box *boxes, int count) {
    if (count <= 0)
        return;
    fprintf(g_file, " %s", label);
    for (int wau = 0; wau < count && wau < 5; wau++)
        fprintf(g_file, " %d,%d,%d,%d", boxes[wau].left, boxes[wau].top, boxes[wau].right, boxes[wau].bottom);
}

static void write_hit(int side, unsigned frame, const Player *player, const Player *opponent, const char *landed) {
    int hit = !strcmp(landed, "hit");
    /* comboModifiers.counter is set for a whole combo that began with a counter hit, so it is read as
     * the combo starts (comboCount 1), not only when it changes. */
    /* A defender going from one hitstun action to another also lands here, changing none of the
     * attacker's combo values: only a hit that changes them counts. */
    int combo_start = hit && player->comboCount == 1 && combo_moved(side, player);
    int counter = combo_start && (player->comboModifiers.value & 0x20);
    /* A hit counters when the defender's pose has chOnHit and the attack has the canCounterHit flag
     * (SokuLib's crashHit). In Dust Storm any attack with the flag counters, whatever the pose, and
     * Meiling's forced counter hits make any attack counter: those are the counter hits off a chOnHit
     * pose. A combo started on a chOnHit pose without one is marked: an attack without the flag, or one
     * from an object, whose flags this line does not show. */
    const char *mark = "";
    if (counter)
        mark = g_counter_hittable[1 - side] ? " (counter hit on a chOnHit pose)"
                                            : " (counter hit off a chOnHit pose: forced, or Dust Storm)";
    else if (combo_start && g_counter_hittable[1 - side])
        mark = " (no counter hit on a chOnHit pose)";

    fprintf(g_file, "%u P%d %s%s by action %u seq %u pose %u (move action %u):", frame, side + 1, landed, mark,
            player->frameState.actionId, player->frameState.sequenceId, player->frameState.poseId,
            g_moves[side].action);
    for (int who = 0; who < 2; who++) {
        int player_side = who ? 1 - side : side;
        const Player *someone = who ? opponent : player;

        for (size_t wau = 0; wau < sizeof g_hit_fields / sizeof g_hit_fields[0]; wau++) {
            int index = player_field_index(g_hit_fields[wau]);
            if (index < 0)
                continue;
            double before = g_previous[player_side][index], now = g_player_fields[index].read(someone);
            if (now != before)
                fprintf(g_file, " P%d %s %g>%g", player_side + 1, g_hit_fields[wau], before, now);
        }
    }
    fprintf(g_file, "\n    boxes then (stage, facing applied): P%d at %g,%g facing %s", side + 1, player->position.x,
            player->position.y, facing_name(player));
    write_world_boxes("attack", player->boxData.hitBoxes, player->boxData.hitBoxCount);
    write_world_boxes("hurt", player->boxData.hurtBoxes, player->boxData.hurtBoxCount);
    fprintf(g_file, "; P%d at %g,%g", 2 - side, opponent->position.x, opponent->position.y);
    write_world_boxes("hurt", opponent->boxData.hurtBoxes, opponent->boxData.hurtBoxCount);
    fputc('\n', g_file);
}

/* How many frames after its first active frame (its own hitbox's, else its object's) the running move
 * is, -1 when it has ended or has no hitbox yet. */
static int landed_late(const move_tracker *move) {
    int first = move->active.count ? move->active.start[0] : move->object_frame;

    if (!move->running || !first)
        return -1;
    return move->frames - first;
}

/* Follows each hit or block that lands, for the move running then (or the last one, for a bullet that
 * lands after it), and writes its advantage once both players are free (the attacker by any free
 * action but a jump, which straight out of the move is a jump cancel). A later hit of the same move
 * keeps the count going; another move's hit starts again. It gives up when the attacker goes into
 * anything but that move, landing or freedom (a cancel, a dash), or the defender is knocked down. Both
 * players freeze together in hitstop, so game frames serve. */
static void track_advantage(int side, unsigned frame, const Player *player) {
    advantage_tracker *advantage = &g_advantages[side];
    const Player *opponent = player->gameData.opponent;

    if (!opponent)
        return;
    unsigned attacker = player->frameState.actionId, defender = opponent->frameState.actionId;
    const move_tracker *move = &g_moves[side];
    int landed = lands(advantage, opponent);
    if (landed)
        write_hit(side, frame, player, opponent, landing_kind(defender));
    if (landed && move->action && (!advantage->armed || advantage->use != move->use)) {
        advantage->armed = 1;
        advantage->action = move->action;
        advantage->use = move->use;
        advantage->landed = landing_kind(defender);
        advantage->since = frame;
        advantage->late = landed_late(move);
        advantage->attacker_free = 0;
        advantage->defender_free = 0;
    }
    if (!advantage->armed)
        return;
    if (!advantage->attacker_free) {
        if (is_free(attacker) && !is_jump(attacker)) {
            advantage->attacker_free = frame;
        } else if ((attacker != advantage->action && !is_landing(attacker)) || move->use != advantage->use) {
            write_advantage(side, frame, advantage, "the attacker went into", attacker);
            return;
        }
    }
    if (!advantage->defender_free) {
        if (is_free(defender)) {
            advantage->defender_free = frame;
        } else if (is_down(defender)) {
            write_advantage(side, frame, advantage, "the defender went down,", defender);
            return;
        }
    }
    if (advantage->attacker_free && advantage->defender_free)
        write_advantage(side, frame, advantage, NULL, 0);
    else if (frame - advantage->since > ADVANTAGE_FRAMES_MAX)
        write_advantage(side, frame, advantage, "too long; the defender was in", defender);
}

/* The fields only the player's character has, on their own line, as the state line writes its own. */
static void write_character_changes(int side, unsigned frame, const Player *player) {
    for (size_t wau = 0; wau < sizeof g_character_fields / sizeof g_character_fields[0]; wau++) {
        if (g_character_fields[wau].character != player->characterIndex)
            continue;
        char start[96];
        format_text(start, "%u P%d %s in action %u:", frame, side + 1, SokuLib::getCharName(player->characterIndex),
                    player->frameState.actionId);
        write_changes(start, g_character_fields[wau].fields, g_character_fields[wau].count, player,
                      &g_character_state[side], NULL);
    }
}

static void probe_side(int side, unsigned frame) {
    SokuLib::BattleManager &manager = SokuLib::getBattleMgr();
    Player *player = (Player *)(side ? &manager.rightCharacterManager : &manager.leftCharacterManager);
    unsigned action = ((unsigned)player->frameState.actionId << 16) | player->frameState.sequenceId;
    char start[128];

    if (action != g_player_action[side]) {
        fprintf(g_file, "%u P%d %s action %u seq %u, at %g,%g facing %s\n", frame, side + 1,
                SokuLib::getCharName(player->characterIndex), player->frameState.actionId,
                player->frameState.sequenceId, player->position.x, player->position.y,
                facing_name(player));
        g_player_action[side] = action;
    }
    format_text(start, "%u P%d state in action %u seq %u pose %u:", frame, side + 1, player->frameState.actionId,
                player->frameState.sequenceId, player->frameState.poseId);
    write_changes(start, g_player_fields, PLAYER_FIELD_COUNT, player, &g_player_state[side], g_refills[side]);
    write_character_changes(side, frame, player);
    write_pose(frame, side, "player", player);
    track_hand(side, frame, player);
    track_skill_levels(side, frame, player);
    g_shown_count[side] = 0;
    if (player->objectList)
        probe_objects(side, frame, player);
    track_move(side, frame, player);
    track_advantage(side, frame, player);
    const CharacterFrameData *data = player->gameData.frameData;
    g_counter_hittable_now[side] = data && data->frameFlags.chOnHit;
}

static int probe_frame(void) {
    unsigned frame = SokuLib::getBattleMgr().frameCount;

    if (frame < g_last_frame_count) {
        reset();
        fprintf(g_file, "-- new battle\n");
    }
    if (frame == g_last_frame_count && frame != 0)
        return 1;   /* paused, or called twice */
    g_last_frame_count = frame;
    for (int wau = 0; wau < 2; wau++) {
        memcpy(g_previous[wau], g_player_state[wau].value, sizeof g_previous[wau]);
        g_counter_hittable[wau] = g_counter_hittable_now[wau];
    }
    char start[64];
    format_text(start, "%u weather:", frame);
    write_changes(start, g_weather_fields, WEATHER_FIELD_COUNT, NULL, &g_weather_state, NULL);
    probe_side(0, frame);
    probe_side(1, frame);
    fflush(g_file);
    return 1;
}

void property_probe_frame(void) {
    if (SokuLib::mainMode != SokuLib::BATTLE_MODE_PRACTICE)
        return;
    if (!g_file) {
        if (!open_file())
            return;
        reset();
    }
    __try {
        probe_frame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        fprintf(g_file, "-- could not read the battle this frame\n");
    }
}

#endif
