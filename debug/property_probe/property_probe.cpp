/* A probe for debug builds only: the properties of each player and of each move, to know which value
 * to change when a card's move or a player's stat is changed later (an item, or a card made stronger).
 *
 * In Practice mode it writes properties.log, beside the mod:
 *   - each player's action as it changes;
 *   - each player's state (HP, spirit, card gauge, combo, timers, multipliers) as it changes, in
 *     SokuLib's names, with the action it changed in. Values that move every frame are written only
 *     when something happens: a timer when it is set, jumps, or runs out, and a gauge (spirit, red HP)
 *     when it falls, starts to refill, and stops;
 *   - the properties of each pose the first time it is shown (by the player or one of its objects):
 *     its frame flags and, when it can hit, damage, proration, limit, stun, card gain, attack level and
 *     attack flags, read from the character's pattern data;
 *   - each object (bullet, effect) as it appears, its HP, hit count and graze counter as they change,
 *     and when it goes, with its counts of same-tier bullet contacts and graze frames then (a bullet's
 *     density number and graze resistance, which the character's code holds; see the README).
 * Nothing about the player or the machine is written. Release builds leave it out. */
#include <math.h>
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

/* How a value's changes are written, so that values that move every frame do not fill the log. */
enum change_kind {
    CHANGE_ANY,     /* every change */
    CHANGE_TIMER,   /* when it leaves 0, reaches 0, or jumps by more than 1 (it was set) */
    CHANGE_GAUGE    /* every fall, the first rise after one (it refills), and where the rise stops */
};

typedef struct {
    const char *name;
    int kind;
    double (*read)(const GameObjectBase *base);
} field;

/* A field by its SokuLib name, read from what every object has, from a player, or from a bullet. */
#define BASE_FIELD(kind, member) \
    { #member, kind, [](const GameObjectBase *base) -> double { return (double)base->member; } }
#define PLAYER_FIELD(kind, member) \
    { #member, kind, [](const GameObjectBase *base) -> double { return (double)((const Player *)base)->member; } }
#define OBJECT_FIELD(kind, member) \
    { #member, kind, [](const GameObjectBase *base) -> double { return (double)((const GameObject *)base)->member; } }

static const field g_player_fields[] = {
    BASE_FIELD(CHANGE_ANY, hp),
    BASE_FIELD(CHANGE_ANY, maxHP),
    PLAYER_FIELD(CHANGE_GAUGE, redHP),
    PLAYER_FIELD(CHANGE_GAUGE, currentSpirit),
    PLAYER_FIELD(CHANGE_ANY, maxSpirit),
    PLAYER_FIELD(CHANGE_TIMER, spiritRegenDelay),
    PLAYER_FIELD(CHANGE_TIMER, timeWithBrokenOrb),
    PLAYER_FIELD(CHANGE_ANY, handInfo.cardGauge),
    PLAYER_FIELD(CHANGE_ANY, handInfo.cardCount),
    PLAYER_FIELD(CHANGE_ANY, comboCount),
    PLAYER_FIELD(CHANGE_ANY, comboDamage),
    PLAYER_FIELD(CHANGE_ANY, comboLimit),
    PLAYER_FIELD(CHANGE_ANY, realLimit),
    PLAYER_FIELD(CHANGE_ANY, comboRate),
    PLAYER_FIELD(CHANGE_ANY, comboModifiers.value),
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
};
#define OBJECT_FIELD_COUNT ((int)(sizeof g_object_fields / sizeof g_object_fields[0]))

/* The values last written for one player or object. */
typedef struct {
    int known;   /* 0 until the first line, which writes every field */
    double value[PLAYER_FIELD_COUNT];
    char rising[PLAYER_FIELD_COUNT];
} field_state;

/* The objects seen on the previous frame. */
typedef struct {
    void *object;
    unsigned action;
    int id;          /* counted from 1 in each battle, to tell objects apart in the log */
    unsigned born;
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
    NULL, "midHit", "lowHit", "airBlockable", "unblockable", NULL, NULL, "grab", NULL, NULL, "crashHit", NULL,
    NULL, NULL, NULL, "knockBack", NULL, NULL, NULL, "guardCrush", "hitsAll", "stagger", "grazable"
};

static FILE *g_file = NULL;
static uintptr_t g_seen[SEEN_MAX];   /* poses already written (their frame data), 0 for none */
static int g_seen_count = 0;
static int g_full_noted = 0;
static unsigned g_last_frame_count = 0;
static unsigned g_player_action[2];
static field_state g_player_state[2];
static seen_object g_objects[2][OBJECTS_MAX];
static seen_object g_objects_now[OBJECTS_MAX];
static int g_object_count[2];
static int g_next_object_id = 1;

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
    memset(g_object_count, 0, sizeof g_object_count);
    g_next_object_id = 1;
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

/* Whether a field's change is written, by its kind; a gauge also notes whether it is rising. */
static int worth_writing(int kind, double before, double now, char *rising) {
    switch (kind) {
    case CHANGE_TIMER:
        return now != before && (before == 0 || now == 0 || fabs(now - before) > 1);
    case CHANGE_GAUGE:
        if (now < before) {
            *rising = 0;
            return 1;
        }
        if (now > before) {
            int started = !*rising;

            *rising = 1;
            return started;
        }
        if (*rising) {
            *rising = 0;
            return 1;
        }
        return 0;
    default:
        return now != before;
    }
}

/* Writes the fields of base that changed since state, each by its kind, on one line after start, and
 * keeps the new values in state. A state not yet known has every field written. */
static void write_changes(const char *start, const field *fields, int count, const GameObjectBase *base,
                          field_state *state) {
    int written = 0;

    for (int wau = 0; wau < count; wau++) {
        double now = fields[wau].read(base);
        double before = state->value[wau];
        int show = !state->known || worth_writing(fields[wau].kind, before, now, &state->rising[wau]);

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

/* The properties of the pose base shows, the first time it is shown in this battle. */
static void write_pose(unsigned frame, int side, const char *who, const GameObjectBase *base) {
    CharacterFrameData *data = base->gameData.frameData;

    if (!data || !first_time(data))
        return;
    fprintf(g_file, "%u P%d %s pose action %u seq %u pose %u: duration %d,", frame, side + 1, who,
            base->frameState.actionId, base->frameState.sequenceId, base->frameState.poseId, data->duration);
    write_flags("frameFlags", data->frameFlags.value, g_frame_flag_names);
    fputc('\n', g_file);
    if (!data->damage && !data->spiritdamage && !data->attackFlags.value && !data->attackBoxes.size())
        return;
    fprintf(g_file,
            "    attack: damage %d ratio %d chipdamage %d spiritdamage %d untech %d power %d limit %d, "
            "onHitPStun %d onHitEStun %d onBlockPStun %d onBlockEStun %d, onHitCardGain %d onBlockCardGain %d, "
            "onAirHitSet %d onGroundHitSet %d, onHitSpeed %g,%g, onHitSFX %d onHitFX %d, attackType %u "
            "comboFlags %02X, %u attack boxes,",
            data->damage, data->ratio, data->chipdamage, data->spiritdamage, data->untech, data->power, data->limit,
            data->onHitPStun, data->onHitEStun, data->onBlockPStun, data->onBlockEStun, data->onHitCardGain,
            data->onBlockCardGain, data->onAirHitSet, data->onGroundHitSet, data->onHitSpeed.x, data->onHitSpeed.y,
            data->onHitSFX, data->onHitFX, (unsigned)data->attackType, (unsigned)data->comboFlags,
            (unsigned)data->attackBoxes.size());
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
        }
        format_text(start, "%u P%d object #%d%s action %u seq %u pose %u:", frame, side + 1, now->id,
                    before ? "" : " new", object->frameState.actionId, object->frameState.sequenceId,
                    object->frameState.poseId);
        write_changes(start, g_object_fields, OBJECT_FIELD_COUNT, object, &now->state);
        write_pose(frame, side, "object", object);
    }
    for (int wau = 0; wau < g_object_count[side]; wau++) {
        const seen_object *old = &g_objects[side][wau];
        int still = 0;

        for (int j = 0; j < now_count; j++)
            if (g_objects_now[j].object == old->object && g_objects_now[j].action == old->action)
                still = 1;
        if (!still)
            fprintf(g_file, "%u P%d object #%d action %u gone after %u frames: last collisionType %s, "
                            "otherProjectileHit %g, grazeCounter %g\n",
                    frame, side + 1, old->id, old->action, frame - old->born,
                    collision_name((int)object_value(old, "collisionType")), object_value(old, "otherProjectileHit"),
                    object_value(old, "grazeCounter"));
    }
    memcpy(g_objects[side], g_objects_now, sizeof(seen_object) * (size_t)now_count);
    g_object_count[side] = now_count;
}

static void probe_side(int side, unsigned frame) {
    SokuLib::BattleManager &manager = SokuLib::getBattleMgr();
    Player *player = (Player *)(side ? &manager.rightCharacterManager : &manager.leftCharacterManager);
    unsigned action = ((unsigned)player->frameState.actionId << 16) | player->frameState.sequenceId;
    char start[128];

    if (action != g_player_action[side]) {
        fprintf(g_file, "%u P%d %s action %u seq %u\n", frame, side + 1, SokuLib::getCharName(player->characterIndex),
                player->frameState.actionId, player->frameState.sequenceId);
        g_player_action[side] = action;
    }
    format_text(start, "%u P%d state in action %u seq %u pose %u:", frame, side + 1, player->frameState.actionId,
                player->frameState.sequenceId, player->frameState.poseId);
    write_changes(start, g_player_fields, PLAYER_FIELD_COUNT, player, &g_player_state[side]);
    write_pose(frame, side, "player", player);
    if (player->objectList)
        probe_objects(side, frame, player);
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
