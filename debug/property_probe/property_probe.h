/* The property probe of debug builds (property_probe.cpp). Release builds make this do nothing. */
#ifndef STS_PROPERTY_PROBE_H
#define STS_PROPERTY_PROBE_H

/* Called on every battle frame. Writes properties.log in Practice mode. */
void property_probe_frame(void);

#endif
