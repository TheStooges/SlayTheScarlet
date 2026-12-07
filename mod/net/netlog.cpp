/* See netlog.h. The log never holds addresses or raw packet bytes, because some packets carry
 * IPs: only packet types, lengths and the decks in GAME_MATCH. */
#include <SokuLib.hpp>
#include <windows.h>
#include <string.h>
#include "format.h"
#include "netlog.h"
#include "log.h"
#include "run_deck.h"
#include "spectator.h"
#include "peers.h"

/* The game's import table entries (v1.10a), found by the OnlinePractice mod's log. */
#define IAT_SENDTO   0x00857290u
#define IAT_RECVFROM 0x00857280u

typedef int (__stdcall *sendto_fn)(UINT_PTR, const char *, int, int, const void *, int);
typedef int (__stdcall *recvfrom_fn)(UINT_PTR, char *, int, int, void *, int *);

static sendto_fn g_og_sendto = NULL;
static recvfrom_fn g_og_recvfrom = NULL;

/* Packets are handled on more than one thread. */
static CRITICAL_SECTION g_lock;

static int g_installed = 0;

/* The seed of the last GAME_MATCH the host sent, which host and client both see (sent on the host,
 * received on the client), and whether there has been one. */
static uint32_t g_match_seed = 0;
static int g_match_seed_known = 0;

/* Replay packets received since the last spectator line, for that line. */
static int g_replies_since_request_line = 0;

static int compare_ids(const void *first, const void *second) {
    return (int)*(const unsigned short *)first - (int)*(const unsigned short *)second;
}

/* Which deck of a profile holds these cards, in any order. The packet's own character and deck bytes
 * cannot be trusted (a client's own part carries junk there), so every deck is searched. Writes the
 * first match to character and slot and returns 1, or returns 0. Reads game memory, so a bad read
 * counts as no. */
static int find_in_profile(int profile, const unsigned short *ids, int count, int *character, int *slot) {
    unsigned short sorted[256];
    unsigned short other[256];
    int deck;
    int wau;

    if (count > 256)
        return 0;
    memcpy(sorted, ids, (size_t)count * 2);
    qsort(sorted, (size_t)count, 2, compare_ids);
    for (deck = 0; deck < 20 * 4; deck++) {
        __try {
            auto &deque = (profile == 1 ? SokuLib::profile1 : SokuLib::profile2).cards[deck / 4][deck % 4];

            if (deque.size != count)
                continue;
            for (wau = 0; wau < count; wau++)
                other[wau] = deque[wau];
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
        qsort(other, (size_t)count, 2, compare_ids);
        if (memcmp(sorted, other, (size_t)count * 2) == 0) {
            *character = deck / 4;
            *slot = deck % 4;
            return 1;
        }
    }
    return 0;
}

static void profile_text(char (&out)[40], int profile, const unsigned short *ids, int count) {
    int character;
    int slot;

    if (count > 0 && find_in_profile(profile, ids, count, &character, &slot))
        format_text(out, "character %d deck %d", character, slot);
    else
        format_text(out, "no");
}

/* Logs one player's part of GAME_MATCH. Returns the offset after it, or -1 if it does not fit. */
static int log_match_player(const char *dir, const char *who, const unsigned char *packet, int len, int offset) {
    unsigned short ids[256];
    char text[1100];
    char in_profile1[40];
    char in_profile2[40];
    size_t used = 0;
    int character;
    int skin;
    int slot;
    int count;
    int wau;

    if (offset + 4 > len)
        return -1;
    character = packet[offset];
    skin = packet[offset + 1];
    slot = packet[offset + 2];
    count = packet[offset + 3];
    offset += 4;
    if (offset + count * 2 + 1 > len)
        return -1;
    text[0] = 0;
    for (wau = 0; wau < count; wau++) {
        ids[wau] = (unsigned short)(packet[offset + wau * 2] | (packet[offset + wau * 2 + 1] << 8));
        used += (size_t)format_bounded(text + used, sizeof text - used, "%u ", (unsigned)ids[wau]);
    }
    slog("%s GAME_MATCH %s: character %d skin %d deck %d, %d cards: %s", dir, who, character, skin, slot, count, text);
    profile_text(in_profile1, 1, ids, count);
    profile_text(in_profile2, 2, ids, count);
    slog("   in profile1: %s. in profile2: %s. the run deck in use: %s",
         in_profile1, in_profile2, count > 0 && deck_is_active(ids, count) ? "yes" : "no");
    return offset + count * 2 + 1;
}

static uint32_t hash_bytes(const unsigned char *bytes, int len) {
    uint32_t hash = 2166136261u;
    int wau;

    for (wau = 0; wau < len; wau++) {
        hash ^= bytes[wau];
        hash *= 16777619u;
    }
    return hash;
}

/* A spectator asks its parent for the match's inputs every 3 frames: CLIENT_GAME, GAME_REPLAY_REQUEST,
 * u32 frame, u8 match (as the protocol notes describe it; not checked against the game). Logging every
 * request would flood the log, so only a new match, or the frame going back, gets a line, with how many
 * requests and replies there were since the last one. A frame going back may be the spectator replaying
 * the end of the last match after reaching the loading screen. */
static void log_replay_request(const unsigned char *packet, int len, int replies_since) {
    static int last_match = -1;
    static unsigned last_frame = 0;
    static int requests = 0;
    unsigned frame;
    int match;

    if (len < 7)
        return;
    frame = (unsigned)packet[2] | (unsigned)packet[3] << 8 | (unsigned)packet[4] << 16 | (unsigned)packet[5] << 24;
    match = packet[6];
    requests++;
    if (match != last_match) {
        slog("spectator: asks for match %d from frame %u (match %d reached frame %u; %d requests, %d replies)",
             match, frame, last_match, last_frame, requests, replies_since);
        requests = 0;
        g_replies_since_request_line = 0;
    } else if (frame < last_frame) {
        slog("spectator: match %d went back from frame %u to %u (%d requests, %d replies)",
             match, last_frame, frame, requests, replies_since);
        requests = 0;
        g_replies_since_request_line = 0;
    }
    last_match = match;
    last_frame = frame;
}

/* The first of each kind of packet: which kinds exist, and which are free for a mod to use. */
static void log_first_of_kind(const char *dir, int sending, int type, int inner, int len) {
    static unsigned seen[128];
    static int seen_count = 0;
    unsigned key = (unsigned)sending << 16 | (unsigned)type << 8 | (unsigned)(inner & 0xFF);
    int wau = 0;

    while (wau < seen_count && seen[wau] != key)
        wau++;
    if (wau < seen_count || seen_count >= 128)
        return;
    seen[seen_count++] = key;
    if (inner >= 0)
        slog("%s first packet of type 0x%02X, event 0x%02X, length %d", dir, type, inner, len);
    else
        slog("%s first packet of type 0x%02X, length %d", dir, type, len);
}

/* A GAME_MATCH packet. It is resent until acknowledged, so it is only logged when it changes. The
 * host's carries the match's seed. */
static void log_match_packet(const char *dir, int sending, const unsigned char *packet, int len) {
    static uint32_t last_match[2] = {0, 0};
    uint32_t hash = hash_bytes(packet, len);

    if (hash == last_match[sending])
        return;
    last_match[sending] = hash;
    int offset = log_match_player(dir, "host", packet, len, 2);
    if (offset >= 0)
        offset = log_match_player(dir, "client", packet, len, offset);
    if (offset < 0) {
        slog("   did not fit the expected layout, length %d", len);
        return;
    }
    if (offset + 7 > len)
        return;
    slog("   stage %d, music %d, match %d", packet[offset], packet[offset + 1], packet[offset + 6]);
    /* After the stage and music bytes, the seed, little-endian. */
    if (packet[0] == SokuLib::HOST_GAME) {
        g_match_seed = (uint32_t)packet[offset + 2] | (uint32_t)packet[offset + 3] << 8
                     | (uint32_t)packet[offset + 4] << 16 | (uint32_t)packet[offset + 5] << 24;
        g_match_seed_known = 1;
    }
}

static void analyze(const char *dir, const unsigned char *packet, int len) {
    int sending = dir[0] == 'S';
    int type;
    int inner = -1;

    if (len < 1)
        return;
    type = packet[0];
    if ((type == SokuLib::HOST_GAME || type == SokuLib::CLIENT_GAME) && len >= 2)
        inner = packet[1];

    EnterCriticalSection(&g_lock);
    log_first_of_kind(dir, sending, type, inner, len);
    if (sending && type == SokuLib::CLIENT_GAME && inner == SokuLib::GAME_REPLAY_REQUEST) {
        log_replay_request(packet, len, g_replies_since_request_line);
        if (len >= 7)
            spectator_on_replay_request(packet[6]);
    }
    if (!sending && type == SokuLib::HOST_GAME && inner == SokuLib::GAME_REPLAY)
        g_replies_since_request_line++;
    if (inner == SokuLib::GAME_MATCH) {
        log_match_packet(dir, sending, packet, len);
        if (sending)
            spectator_on_sent_match(packet, len);
        else
            spectator_on_match(packet, len);
    }
    LeaveCriticalSection(&g_lock);
}

static int __stdcall hook_sendto(UINT_PTR socket_handle, const char *buf, int len, int flags, const void *to,
                                 int tolen) {
    __try {
        if (buf && len > 0) {
            analyze("SEND", (const unsigned char *)buf, len);
            peers_on_send(socket_handle, (const unsigned char *)buf, len, to, tolen);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        /* A fault in the mod's own reading must not stop the packet: the game sends it as usual. */
    }
    return g_og_sendto(socket_handle, buf, len, flags, to, tolen);
}

static int __stdcall hook_recvfrom(UINT_PTR socket_handle, char *buf, int len, int flags, void *from, int *fromlen) {
    int received = g_og_recvfrom(socket_handle, buf, len, flags, from, fromlen);
    int own = 0;

    __try {
        if (received > 0 && buf) {
            own = peers_on_receive(socket_handle, (const unsigned char *)buf, received, from, fromlen ? *fromlen : 0);
            if (!own)
                analyze("RECV", (const unsigned char *)buf, received);
            /* Giuroll's 0x6E: the opponent left the screen after the match. */
            if (!own && (unsigned char)buf[0] == 0x6E)
                share_note_opponent_left();
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        /* A fault in the mod's own reading must not stop the packet: the game receives it as usual. */
    }
    /* The mod's own packets are hidden from the game the way Giuroll hides the packet types it drops: a
     * packet that fills the whole buffer is thrown away. Giuroll would also drop it by its type. */
    if (own) {
        static int logged = 0;

        if (!logged) {
            logged = 1;
            slog("peers: hid the mod's packet from the game as one of %d bytes", len);
        }
        return len;
    }
    return received;
}

int netlog_match_seed(uint32_t *seed) {
    int known;

    if (!g_installed)
        return 0;
    EnterCriticalSection(&g_lock);
    known = g_match_seed_known;
    *seed = g_match_seed;
    LeaveCriticalSection(&g_lock);
    return known;
}

void netlog_install(int observer) {
    InitializeCriticalSection(&g_lock);
    g_installed = 1;
    spectator_install();
    g_og_sendto = *(sendto_fn *)IAT_SENDTO;
    g_og_recvfrom = *(recvfrom_fn *)IAT_RECVFROM;
    peers_install(observer, (void *)g_og_sendto);
    *(sendto_fn *)IAT_SENDTO = hook_sendto;
    *(recvfrom_fn *)IAT_RECVFROM = hook_recvfrom;
}

void netlog_scene(const char *name) {
    static const char *last = NULL;

    if (name == last)
        return;
    /* Online the screen after a match runs on top of the battle scene, so they alternate
     * every frame. Only the change to that screen is worth a line. */
    if (last && strstr(last, "after a match") && strstr(name, "battle"))
        return;
    last = name;
    slog("now in: %s (main mode %d, submode %d). left: character %d deck %d. right: character %d deck %d",
         name, (int)SokuLib::mainMode, (int)SokuLib::subMode,
         (int)SokuLib::leftPlayerInfo.character, (int)SokuLib::leftPlayerInfo.deck,
         (int)SokuLib::rightPlayerInfo.character, (int)SokuLib::rightPlayerInfo.deck);
}
