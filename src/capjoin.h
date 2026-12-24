/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CAPJOIN_H
#define ZYPEROS_CAPJOIN_H

/* The launcher's place at the capture of the whole system (src/capshare.h),
 * for as long as there is one: it joins from its own loops, and what its
 * frames say then is src/private.h's. A capture that begins finds the
 * launcher within a quarter of a second, and with none this asks for a socket
 * that is not there four times a second. */
#include <stdbool.h>

/* At every poll of the buttons, whatever screen polls */
void capjoin_poll(void);
/* The same from the loop that waits behind a game in Diatom, which draws no
 * frame. True as it joined: a pop-up up over the game then was put there with
 * nobody looking on, and is to go. */
bool capjoin_behind(void);

#endif
