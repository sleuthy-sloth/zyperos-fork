CHECKS += check-vidplace
#@ slots: 1
#| A video's place (the `video.<path>` row, src/vidplace.h) as the queue moves: the rules walked
#| against rows in memory (kept in a file's middle by R1 and L1, the file arrived at untouched in
#| its first minute, none for a file played out or left in its last minute, a power-off, a restart,
#| repeat one, a write every 30 s of playing and no more); then the real launcher in desk mode's
#| dummy window against a stand-in daemon (`ZYPEROS_MP4_SOCKET`), a series moved through with R1,
#| L1 and a file ending by itself, one of those with the old file's second still on its way from
#| the daemon, and one played on with no key pressed. Every wait is for an event
