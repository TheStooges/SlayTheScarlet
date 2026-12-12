/* A probe for finding which sounds each card makes in a match, so the offer screens can play them.
 * The link is not in the game's data: each character's code plays its sounds partway through a move.
 * So this watches: every sound loaded (its file) and every sound played (by whom, during which move
 * and frame) goes to sounds.log beside the DLL, for a script to group by card, with each match's
 * characters. Only in a Debug build (STS_SOUND_PROBE), as it patches the start of three game functions; a
 * release never does.
 *
 * Each patch replaces a function's first instructions with a jump here. Those instructions are copied
 * after the logging, then the function carries on where they ended. They were read from th123.exe
 * (v1.10a), and are checked before patching. Another mod may have put its own jump there already (one
 * in the usual bundle has, on the sound manager's play): then the probe goes first and carries on into
 * that mod's jump, as the game would have. Anything else is left alone and logged. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "internal.h"

/* CharacterManager::playSE: id 0-255 into the sound table at +0x164, then plays it. */
#define PLAY_SE_ADDRESS 0x464980
static const unsigned char g_play_se_start[] = {0x8B, 0x44, 0x24, 0x04, 0x3D, 0xFF, 0x00, 0x00, 0x00}; /* mov eax,[esp+4]; cmp eax,0xFF */

/* The sound manager's play: every sound the game plays, by handle. */
#define PLAY_SOUND_ADDRESS 0x401D50
static const unsigned char g_play_sound_start[] = {0x8B, 0x44, 0x24, 0x04, 0x85, 0xC0}; /* mov eax,[esp+4]; test eax,eax */

/* The sound manager's load: a file, giving its handle. */
#define LOAD_SOUND_ADDRESS 0x401AF0
static const unsigned char g_load_sound_start[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8}; /* push ebp; mov ebp,esp; and esp,-8 */

/* Where an object keeps what it is doing (see SokuLib's ObjectManager). */
#define OBJECT_ACTION 0x13C
#define OBJECT_FRAME 0x144
#define OBJECT_SOUND_TABLE 0x164
#define OBJECT_OWNER 0x168

/* A player's hand (see SokuLib's HandContainer): cards, how many slots, the first card's slot, how
 * many cards. The first card is the one a card move uses. */
#define PLAYER_HAND 0x5E8
#define HAND_CARDS 0x04
#define HAND_SLOTS 0x08
#define HAND_FIRST 0x0C
#define HAND_SIZE 0x10

/* Moves that come from cards: skills (500-599), spell cards (600-689), and the card moves (690-699). */
#define CARD_MOVES_FIRST 500
#define CARD_MOVES_LAST 699

static int g_probe_on = 0;

/* Battle frames counted since the probe went in: each line gives the frame it happened on, so a
 * sound can be timed from the card that caused it, even after the card's move has ended. */
static unsigned g_probe_frame = 0;

static DWORD g_play_se_resume = PLAY_SE_ADDRESS + sizeof g_play_se_start;
static DWORD g_play_sound_resume = PLAY_SOUND_ADDRESS + sizeof g_play_sound_start;
/* Another mod's hook on a function, entered as the function itself would be; 0 if there is none. */
static DWORD g_play_se_chain = 0;
static DWORD g_play_sound_chain = 0;
typedef int *(__thiscall *load_sound_function)(void *manager, int *handle, const char *path);
static load_sound_function g_load_sound_original = NULL;

/* sounds.log, restarted each launch. Sounds are also played from threads other than the game's. */
static FILE *g_file = NULL;
static CRITICAL_SECTION g_file_lock;

static void probe_log(const char *format, ...)
{
    va_list args;

    EnterCriticalSection(&g_file_lock);
    if (!g_file) {
        char path[MAX_PATH + 32];

        format_text(path, "%ssounds.log", g_dir);
        g_file = fopen(path, "w");
    }
    if (g_file) {
        fprintf(g_file, "[%lu] ", (unsigned long)GetTickCount());
        va_start(args, format);
        vfprintf(g_file, format, args);
        va_end(args);
        fputc('\n', g_file);
        fflush(g_file);
    }
    LeaveCriticalSection(&g_file_lock);
}

/* "left", "right", or "other" for an object, by the player it belongs to. */
static const char *side_of(char *player)
{
    SokuLib::BattleManager *battle = *reinterpret_cast<SokuLib::BattleManager **>(0x8985E4);

    if (!battle)
        return "none";
    if (player == reinterpret_cast<char *>(&battle->leftCharacterManager))
        return "left";
    if (player == reinterpret_cast<char *>(&battle->rightCharacterManager))
        return "right";
    return "other";
}

static void __cdecl log_play_se(char *object, int id)
{
    __try {
        char *owner = *reinterpret_cast<char **>(object + OBJECT_OWNER);
        int *table = *reinterpret_cast<int **>(object + OBJECT_SOUND_TABLE);
        int handle = table && id >= 0 && id < 256 ? table[id] : 0;
        int is_player = owner == object || !owner;

        if (is_player)
            probe_log("probe se: at %u, %s player, action %d frame %u, se %d, handle %d", g_probe_frame, side_of(object),
                 (int)*reinterpret_cast<unsigned short *>(object + OBJECT_ACTION),
                 *reinterpret_cast<unsigned *>(object + OBJECT_FRAME), id, handle);
        else
            probe_log("probe se: at %u, %s object (action %d frame %u), player action %d frame %u, se %d, handle %d",
                 g_probe_frame, side_of(owner), (int)*reinterpret_cast<unsigned short *>(object + OBJECT_ACTION),
                 *reinterpret_cast<unsigned *>(object + OBJECT_FRAME),
                 (int)*reinterpret_cast<unsigned short *>(owner + OBJECT_ACTION),
                 *reinterpret_cast<unsigned *>(owner + OBJECT_FRAME), id, handle);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        probe_log("probe se: se %d, could not read the object", id);
    }
}

/* Every sound, with the code that played it and, in a match, what both players were doing. */
static void __cdecl log_play_sound(int handle, DWORD caller)
{
    __try {
        SokuLib::BattleManager *battle = *reinterpret_cast<SokuLib::BattleManager **>(0x8985E4);

        if (!handle)
            return;
        if (battle) {
            char *left = reinterpret_cast<char *>(&battle->leftCharacterManager);
            char *right = reinterpret_cast<char *>(&battle->rightCharacterManager);

            probe_log("probe play: at %u, handle %d from %08x, left action %d frame %u, right action %d frame %u",
                 g_probe_frame, handle, (unsigned)caller, (int)*reinterpret_cast<unsigned short *>(left + OBJECT_ACTION),
                 *reinterpret_cast<unsigned *>(left + OBJECT_FRAME),
                 (int)*reinterpret_cast<unsigned short *>(right + OBJECT_ACTION),
                 *reinterpret_cast<unsigned *>(right + OBJECT_FRAME));
        } else {
            probe_log("probe play: handle %d from %08x", handle, (unsigned)caller);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        probe_log("probe play: handle %d, could not read the players", handle);
    }
}

/* Logs, puts ecx back, runs the two copied instructions, and carries on in the game's function. The
 * flags from the copied compare or test reach the jump that follows them there. */
static __declspec(naked) void play_se_hook(void)
{
    __asm {
        push ecx
        push dword ptr [esp + 8]
        push ecx
        call log_play_se
        add esp, 8
        pop ecx
        cmp dword ptr [g_play_se_chain], 0
        je own_start
        jmp dword ptr [g_play_se_chain]
    own_start:
        mov eax, [esp + 4]
        cmp eax, 0xFF
        jmp dword ptr [g_play_se_resume]
    }
}

static __declspec(naked) void play_sound_hook(void)
{
    __asm {
        push ecx
        push dword ptr [esp + 4]
        push dword ptr [esp + 12]
        call log_play_sound
        add esp, 8
        pop ecx
        cmp dword ptr [g_play_sound_chain], 0
        je own_start
        jmp dword ptr [g_play_sound_chain]
    own_start:
        mov eax, [esp + 4]
        test eax, eax
        jmp dword ptr [g_play_sound_resume]
    }
}

static int *__fastcall load_sound_hook(void *manager, void *unused, int *handle, const char *path)
{
    int *result = g_load_sound_original(manager, handle, path);

    (void)unused;
    probe_log("probe file: %s is handle %d", path ? path : "?", result ? *result : 0);
    return result;
}

/* Replaces the instructions at address, which must be `expected`, with a jump to target. If another
 * mod's jump is there instead and chain is given, it is kept in *chain for the hook to carry on into,
 * and replaced with ours. */
static int patch_jump(DWORD address, const unsigned char *expected, size_t length, void *target, DWORD *chain)
{
    unsigned char *code = reinterpret_cast<unsigned char *>(address);
    DWORD old;
    size_t wau;

    if (memcmp(code, expected, length) != 0) {
        char found[3 * 16 + 1];

        for (wau = 0; wau < length && wau < 16; wau++)
            format_bounded(found + 3 * wau, sizeof found - 3 * wau, "%02x ", code[wau]);
        if (chain && code[0] == 0xE9) {
            *chain = address + 5 + *reinterpret_cast<DWORD *>(code + 1);
            length = 5;
            probe_log("probe: another mod jumps from %08x to %08x; the probe goes first, then on to it", (unsigned)address,
                 (unsigned)*chain);
        } else {
            probe_log("probe: the code at %08x is not as expected (%s), so it is left alone", (unsigned)address, found);
            return 0;
        }
    }
    VirtualProtect(code, length, PAGE_EXECUTE_READWRITE, &old);
    code[0] = 0xE9;
    *reinterpret_cast<DWORD *>(code + 1) = reinterpret_cast<DWORD>(target) - (address + 5);
    for (wau = 5; wau < length; wau++)
        code[wau] = 0x90;
    VirtualProtect(code, length, old, &old);
    FlushInstructionCache(GetCurrentProcess(), code, length);
    return 1;
}

/* The card at the front of a player's hand, or -1. */
static int first_card(char *player)
{
    char *hand = player + PLAYER_HAND;
    unsigned size = *reinterpret_cast<unsigned *>(hand + HAND_SIZE);
    int slots = *reinterpret_cast<int *>(hand + HAND_SLOTS);
    unsigned short **cards = *reinterpret_cast<unsigned short ***>(hand + HAND_CARDS);

    if (size == 0 || slots <= 0 || !cards)
        return -1;
    return *cards[*reinterpret_cast<int *>(hand + HAND_FIRST) % slots];   /* a Card starts with its id */
}

void sound_probe_battle_frame(void)
{
    static int last_action[2] = {-1, -1}, last_card[2] = {-1, -1};
    static SokuLib::BattleManager *last_battle = NULL;
    static unsigned last_frame_count = 0;
    int side;

    if (!g_probe_on)
        return;
    g_probe_frame++;
    __try {
        SokuLib::BattleManager *battle = *reinterpret_cast<SokuLib::BattleManager **>(0x8985E4);

        if (!battle)
            return;
        /* A new match: whose cards the moves are, for the script. */
        if (battle != last_battle || battle->frameCount < last_frame_count) {
            probe_log("probe match left: character %d", (int)SokuLib::leftPlayerInfo.character);
            probe_log("probe match right: character %d", (int)SokuLib::rightPlayerInfo.character);
        }
        last_battle = battle;
        last_frame_count = battle->frameCount;
        for (side = 0; side < 2; side++) {
            char *player = reinterpret_cast<char *>(side ? &battle->rightCharacterManager : &battle->leftCharacterManager);
            int action = *reinterpret_cast<unsigned short *>(player + OBJECT_ACTION);
            int card = first_card(player);

            if (action != last_action[side] && action >= CARD_MOVES_FIRST && action <= CARD_MOVES_LAST)
                probe_log("probe card: at %u, %s player starts action %d from %d; the first card in hand was %d, now %d",
                     g_probe_frame, side ? "right" : "left", action, last_action[side], last_card[side], card);
            last_action[side] = action;
            last_card[side] = card;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void sound_probe_install(void)
{
    unsigned char *trampoline;

    InitializeCriticalSection(&g_file_lock);
    g_probe_on = 1;
    slog("probe: the sound probe writes sounds.log");

    /* The load is called from the game as before, through the copied start and a jump back. */
    trampoline = static_cast<unsigned char *>(VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!trampoline) {
        probe_log("probe: no memory for the load hook");
        return;
    }
    memcpy(trampoline, g_load_sound_start, sizeof g_load_sound_start);
    trampoline[sizeof g_load_sound_start] = 0xE9;
    *reinterpret_cast<DWORD *>(trampoline + sizeof g_load_sound_start + 1) =
        (LOAD_SOUND_ADDRESS + sizeof g_load_sound_start) - reinterpret_cast<DWORD>(trampoline + sizeof g_load_sound_start + 5);
    g_load_sound_original = reinterpret_cast<load_sound_function>(trampoline);

    /* Each on its own, so one left alone does not stop the others. */
    if (patch_jump(LOAD_SOUND_ADDRESS, g_load_sound_start, sizeof g_load_sound_start, reinterpret_cast<void *>(load_sound_hook), NULL))
        probe_log("probe: logging sounds loaded");
    if (patch_jump(PLAY_SE_ADDRESS, g_play_se_start, sizeof g_play_se_start, reinterpret_cast<void *>(play_se_hook),
                   &g_play_se_chain))
        probe_log("probe: logging character sounds played");
    if (patch_jump(PLAY_SOUND_ADDRESS, g_play_sound_start, sizeof g_play_sound_start, reinterpret_cast<void *>(play_sound_hook),
                   &g_play_sound_chain))
        probe_log("probe: logging every sound played");
}
