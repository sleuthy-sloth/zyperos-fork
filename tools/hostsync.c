/* SPDX-License-Identifier: GPL-3.0-only */
/* sync() for the programs a computer builds and the checks run (the host
 * launcher, mk/native.mk; the host updater, the Makefile's
 * build-native/zyperos-update): nothing. On a handheld it is the card; here
 * it would be every disk of the computer, a network share among them, and a
 * check waits minutes on one that is busy. Linked before the C library, so
 * the program's call is this one. A file's own fsync stays the real one, and
 * a handheld's build never has this file. tools/checksync-check.sh keeps it
 * so; tools/checkbin/sync is the scripts' own. */
#include <unistd.h>

void sync(void)
{
}
