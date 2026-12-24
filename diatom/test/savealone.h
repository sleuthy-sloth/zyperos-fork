/* SPDX-License-Identifier: GPL-3.0-only */
/* src/save.c by itself, for a test of battery saves with no core, no window
 * and no build of Diatom: included after save.c, it stands in for what save.c
 * asks of the rest of Diatom, and is a core of plain memory. One folder in
 * /tmp is the card's Saves/. */
#ifndef SAVEALONE_H
#define SAVEALONE_H

/* None of it for a battery save but the log */
static int errors;              /* said in the log */
void diatom_port_log(diatom_log_level l, const char *m)
{
	(void)m;
	if (l == DIATOM_LOG_ERROR) __atomic_add_fetch(&errors, 1, __ATOMIC_SEQ_CST);
}
uint32_t diatom_cheevos_progress_size(void) { return 0; }
bool diatom_cheevos_progress_save(uint8_t *b, uint32_t n) { (void)b; (void)n; return false; }
void diatom_cheevos_progress_restore(const uint8_t *b, uint32_t n) { (void)b; (void)n; }
bool diatom_core_kind_from_shelf(void) { return false; }

static int fails;

static void check(bool ok, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	printf(ok ? "  ok   " : "  FAIL ");
	vprintf(fmt, ap);
	printf("\n");
	va_end(ap);
	if (!ok) fails++;
}

/* The core: `ram_n` bytes of save RAM at load, `ram_then` once it runs */
#define RAM_MAX 0x12000
static uint8_t ram[RAM_MAX];
static size_t ram_n, ram_then;
static bool running;
static char saves[] = "/tmp/diatom-save-XXXXXX";

static void *core_data(unsigned id)
{
	return id == RETRO_MEMORY_SAVE_RAM && ram_n ? ram : NULL;
}

static size_t core_size(unsigned id)
{
	return id != RETRO_MEMORY_SAVE_RAM ? 0 : running ? ram_then : ram_n;
}

/* A game started as a session starts it, its core's save RAM empty (0xff) */
static inline void game_start(const char *name, size_t n)
{
	static diatom_core c;
	char rom[256];

	c.get_memory_data = core_data;
	c.get_memory_size = core_size;
	ram_n = ram_then = n;
	running = false;
	memset(ram, 0xff, sizeof ram);
	snprintf(rom, sizeof rom, "/roms/%s.gb", name);
	diatom_save_init(&c, saves, rom);
	running = true;
}

#endif
