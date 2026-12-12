/* Logs every sound loaded and played, to find which sounds each card makes. Only for development:
 * main.cpp installs it when sound_probe.txt is beside the DLL. */
#ifndef STS_SOUND_PROBE_H
#define STS_SOUND_PROBE_H

void sound_probe_install(void);

/* Once a frame in a match: logs each card or skill move a player starts, with the card used. */
void sound_probe_battle_frame(void);

#endif
