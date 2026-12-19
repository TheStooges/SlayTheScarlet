/* Which of the machines this one talks to online have the mod: the handshake that starts full mode.
 *
 * Each machine sends a short hello to the peers it exchanges game packets with: its parent (the host,
 * for the client; the client or another spectator, for a spectator) and its children (the client, for
 * the host; spectators). A peer with the mod answers, and only such peers are ever sent anything else.
 * The hello's packet type is in the range Giuroll drops (0x6F-0x80), so a peer without the mod never
 * sees it, and a peer gives up on hellos after a few seconds without an answer. */
#ifndef STS_PEERS_H
#define STS_PEERS_H

#include <stdint.h>
#include <windows.h>
#include "deck.h"

/* What a change says. A status has no cards: sent at the start of a battle, it tells spectators why no
 * change of that side will come after the match. */
typedef enum {
    PEER_CHANGE_CARDS,        /* the cards that came in and left */
    PEER_STATUS_NO_RUN_DECK,  /* the player is not playing this match with a run deck */
    PEER_STATUS_NO_MOD        /* the player does not have the mod: sent by their opponent */
} peer_change_kind;

/* A change of one player's deck since the last match, as sent between machines with the mod. It goes
 * with the next match after it arrives. */
typedef struct {
    peer_change_kind kind;
    int side;              /* 0 the host's deck, 1 the client's */
    int character;
    int serial;            /* counts up with each change the sender makes, 0-255 */
    int opponent_may_see;  /* the sender lets the other player see it */
    int finished;          /* the sender is done with the screen after the match: this is the whole change */
    sts_deck added;
    sts_deck removed;
} peer_deck_change;

/* The relation of a peer to this machine, as the game's own packets show it. */
typedef enum {
    PEER_UNKNOWN,
    PEER_PARENT,  /* sends us HOST_GAME packets */
    PEER_CHILD    /* sends us CLIENT_GAME packets */
} peer_relation;

/* Call once, before the network hooks go in, with the game's own sendto. With send_nothing set (the
 * log-only observer), the handshake is left out and this machine behaves as one without the mod. */
void peers_install(int send_nothing, void *original_sendto);

/* Every packet the game sends, before it is sent. to is the game's address structure. */
void peers_on_send(UINT_PTR socket_handle, const unsigned char *packet, int len, const void *to, int tolen);

/* Every packet received. Returns 1 if it was the mod's own, so the caller hides it from the game. */
int peers_on_receive(UINT_PTR socket_handle, const unsigned char *packet, int len, const void *from, int fromlen);

/* This machine's settings hash, the same without the set seed, a hash of the set seed, whether the
 * settings have loaded, and whether this player shares deck changes with the opponent. Called by the
 * game's thread whenever they may have changed. */
void peers_set_settings(uint32_t hash, uint32_t rules_hash, uint32_t seed_hash, int known, int shares);

/* For a player whose opponent has the mod. Each is 0 when the two match, so nothing shows then.
 * Version: the opponent has another build of the mod (another version, or a build of its own), or one
 * older than 0.7, which does not say. Rules and seed are only compared on the same build: rules
 * leave out the set seed, and the seed is for events, where everyone uses the same one. */
int peers_opponent_version_differs();
int peers_opponent_rules_differ();
int peers_opponent_seed_differs();

/* 1 if this machine is a player and its opponent has the mod and shares deck changes. Stops being 1
 * when the opponent leaves. */
int peers_opponent_shares();

/* 1 if this machine is a player and its opponent did not answer the hellos: it does not have the mod. */
int peers_opponent_lacks_mod();

/* The player chose to go: closed the game, or pressed Esc. A QUIT sent soon after is the player quitting,
 * and the opponent's mod is told. Called by the game's thread. */
void peers_note_quitting();

/* 1 if this player or their opponent (when they have the mod) quit the last connection, rather than it
 * dropping. Clears it, for the next connection. */
int peers_take_quit();

/* Delivers this machine's own deck change to every peer with the mod. A newer change of the same side
 * replaces the one being delivered. Called by the game's thread. */
void peers_send_change(const peer_deck_change *change);

/* Each change of a deck that arrives from a peer, newer than any seen of that side, once it is being
 * passed on. Called from the network thread with the peers' lock held: it must not call into peers. */
void changes_on_received(const peer_deck_change *change);

/* The connection is over (no peer left). Called with the peers' lock held: it must not call into peers. */
void changes_on_connection_end();

#endif
