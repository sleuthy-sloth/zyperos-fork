/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > Display > Home Systems (1.0.6): which shelves the home shows.
 *
 * Asked for on the Discord (Garisaan: "can we have the option to hide/reveal
 * ROM sections on the main menu? I'd like to hide the Ports menu"), and my
 * picks: a page in MENU with a switch for every system that has games on the
 * card (a system with none is not on the home anyway, so it is not on the
 * page either: no PSP row on a card with no PSP games), and for Favorites and
 * Recents, a new shelf of the ten games played last (src/shelfbuild.c). All
 * of them On as they ship.
 *
 * A system turned off leaves the home, and with it Random Game and Search;
 * its games stay on Favorites and Recents and start from there (Davistoa's
 * ask, my OK on 2026-11-19: app.parked in src/app.h), on the card and in File
 * Transfer, and its shelf comes back the moment it is turned on again.
 * Nothing is deleted and nothing is moved.
 *
 * The setting is one word in the device database, HOMESYS_KEY: the tags that
 * are off, with commas ("PRT,RECENT"), so a card with none off has no row at
 * all and a new system is On without anyone saying so. Favorites, Recents,
 * Collections and Screenshots are in it by their shelves' tags, FAV, RECENT,
 * COLL and SHOT.
 *
 * Plain C, no SDL and no database: the launcher reads and writes the word
 * (src/homesys_screen.c), and tools/homesys-check.c holds this. */
#ifndef ZYPEROS_HOMESYS_H
#define ZYPEROS_HOMESYS_H

#include <stdbool.h>
#include <stddef.h>

#define HOMESYS_KEY     "home.hidden"
#define HOMESYS_FAV     "FAV"
#define HOMESYS_RECENT  "RECENT"
/* Collections (src/collect.h, 1.0.7): the player's own lists, after Recents */
#define HOMESYS_COLL    "COLL"
/* Screenshots (src/shotname.h, DESIGN.md 11.68): the Screenshot hotkey's
 * pictures, after Collections, once the card has one */
#define HOMESYS_SHOT    "SHOT"
/* All Games (DESIGN.md 11.88): every game on the card in one shelf, after
 * the other groups. The one shelf that is Off as it ships (my ask,
 * 2026-12-12: "Off by default"), so it is never in home.hidden, whose
 * tags are the ones turned OFF: its switch is a word of its own,
 * HOMESYS_ALL_KEY, "on" when it is on and anything else or nothing when
 * it is off. homesys_shown and homesys_set take its tag as the others'. */
#define HOMESYS_ALL     "ALL"
#define HOMESYS_ALL_KEY "home.all"
/* What Recents holds: the games played last, newest first */
#define HOMESYS_RECENTS 10
/* Tags the word can hold, and the word's longest */
#define HOMESYS_MAX     96
#define HOMESYS_WORD    (HOMESYS_MAX * 9)

/* The word as the database keeps it, taken as the setting; NULL or "" is
 * every shelf on. Tags past HOMESYS_MAX are dropped. */
void homesys_parse(const char *word);

/* The setting as its word, into out (n bytes; HOMESYS_WORD is enough), in the
 * order the tags were turned off */
void homesys_word(char *out, size_t n);

/* Whether the shelf with `tag` is on the home: true unless it was turned off */
bool homesys_shown(const char *tag);

/* Turn it on or off; true when that changed the setting */
bool homesys_set(const char *tag, bool shown);

/* How many tags are off (All Games' own switch not among them) */
int homesys_hidden_count(void);

/* All Games' switch from its word (HOMESYS_ALL_KEY's value, NULL for none),
 * and as its word */
void homesys_all_parse(const char *word);
const char *homesys_all_word(void);

/* ZyperOS Installer's Systems step (installer/src-tauri/src/home.rs): an
 * erase puts the tags it turned off in zyperos-home.txt on the card's boot
 * partition, a hidden= line and comments; launch.sh copies the file here,
 * into the device's folder in .userdata, at the card's first start, and the
 * launcher reads it once before homesys_load (homesys_setup). */
#define HOMESYS_SETUP_FILE "home-setup.txt"

/* The file's text, its hidden= line taken as the setting (homesys_parse,
 * so spaces and repeats read as the page would write them), and its word
 * into out (n bytes); false, with the setting as it was, when the text has
 * no such line or the line no tag. */
bool homesys_setup_word(const char *text, char *out, size_t n);

#endif
