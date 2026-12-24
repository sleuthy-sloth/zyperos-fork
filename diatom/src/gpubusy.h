/* How long the GPU worked for this program, from the kernel's own count
 * (fdinfo's drm-engine lines: panfrost, panthor and others keep them). For
 * the PSP's Frame Rate on Auto (autorate.h): a game held at 30 may go back
 * to 60 only if the GPU has room for it too. */
#ifndef DIATOM_GPUBUSY_H
#define DIATOM_GPUBUSY_H

/* A game that needs it starts: panfrost counts only while its `profiling`
 * switch is on, so it is turned on, and gpubusy_end puts it back */
void gpubusy_begin(void);
void gpubusy_end(void);

/* Microseconds since the last call, of the engine that worked the most, or
 * -1 where the kernel does not say or on the first call. Work that overlaps
 * may count twice: never too little. */
double gpubusy_take(void);

#endif /* DIATOM_GPUBUSY_H */
