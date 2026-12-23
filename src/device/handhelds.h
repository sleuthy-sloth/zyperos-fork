/* SPDX-License-Identifier: GPL-3.0-only */
/* The handhelds in the tree, in config/handhelds' order: written from it
 * by tools/handhelds.py (make device-files). Do not edit; change
 * config/handhelds and write it again (make check-devicegen holds it).
 *
 * ZY_HANDHELDS(X) calls X(id) once a handheld, so a list of every one is
 * made from the one list: src/profile.c's linked profiles, profile.h's
 * externs. ZY_IMAGES(X) calls it once a handheld with an image of its
 * own: build.h's externs, tools/devicegen.c's builds.
 *
 * ZY_CARRIED_BY_<image>(X) calls it once a handheld that image carries
 * (a line "id image"), and is empty for an image that carries none: a
 * device build links its own profile and these (mk/cross.mk names the
 * macro), and wears the one the boot names (src/profile.c). */
#ifndef ZYPEROS_DEVICE_HANDHELDS_H
#define ZYPEROS_DEVICE_HANDHELDS_H

#define ZY_HANDHELDS(X) X(pixel2) X(brick) X(smartpro) X(r36s) X(rg35xxsp) X(g350) X(smartpros) X(r36splus) X(r36h) X(rgb20s) X(brickpro) X(r46h) X(r36hpromax)
#define ZY_IMAGES(X) X(pixel2) X(brick) X(smartpro) X(r36s) X(rg35xxsp) X(g350) X(smartpros)
#define ZY_CARRIED_BY_pixel2(X)
#define ZY_CARRIED_BY_brick(X) X(brickpro)
#define ZY_CARRIED_BY_smartpro(X)
#define ZY_CARRIED_BY_r36s(X) X(r36splus) X(r36h) X(rgb20s) X(r46h) X(r36hpromax)
#define ZY_CARRIED_BY_rg35xxsp(X)
#define ZY_CARRIED_BY_g350(X)
#define ZY_CARRIED_BY_smartpros(X)

#endif
