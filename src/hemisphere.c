/* SPDX-License-Identifier: GPL-3.0-only */
/* Which half of the world a time zone is in. See src/hemisphere.h. */
#include "hemisphere.h"

#include <string.h>

/* The zone database's names south of the equator, a region each, their last
 * parts with a space round each; a region that is all south is "*". Names
 * within half a degree of it are left north. */
static const struct { const char *region, *names; } SOUTH[] = {
	{ "Africa/", " Blantyre Brazzaville Bujumbura Dar_es_Salaam Gaborone Harare Johannesburg Kigali Kinshasa Luanda Lubumbashi Lusaka "
	             "Maputo Maseru Mbabane Nairobi Windhoek " },
	{ "America/Argentina/", "*" },
	{ "America/", " Araguaina Asuncion Bahia Belem Buenos_Aires Campo_Grande Catamarca Cordoba Coyhaique Cuiaba Eirunepe Fortaleza "
	              "Guayaquil Jujuy La_Paz Lima Maceio Manaus Mendoza Montevideo Noronha Porto_Acre Porto_Velho Punta_Arenas Recife "
	              "Rio_Branco Rosario Santarem Santiago Sao_Paulo " },
	{ "Antarctica/", "*" },
	{ "Asia/", " Dili Jakarta Jayapura Makassar Ujung_Pandang " },
	{ "Atlantic/", " South_Georgia St_Helena Stanley " },
	{ "Australia/", "*" },
	{ "Brazil/", "*" },
	{ "Chile/", "*" },
	{ "Indian/", " Antananarivo Chagos Christmas Cocos Comoro Mahe Mauritius Mayotte Reunion " },
	{ "Pacific/", " Apia Auckland Bougainville Chatham Easter Efate Enderbury Fakaofo Fiji Funafuti Galapagos Gambier Guadalcanal "
	              "Kanton Marquesas Nauru Niue Norfolk Noumea Pago_Pago Pitcairn Port_Moresby Rarotonga Samoa Tahiti Tongatapu Wallis " },
	{ "NZ", "*" },
};

bool zone_south(const char *zone)
{
	if (!zone) return false;
	for (size_t i = 0; i < sizeof SOUTH / sizeof *SOUTH; i++) {
		const size_t n = strlen(SOUTH[i].region), l = strlen(zone);
		const char *p = SOUTH[i].names;

		if (strncmp(zone, SOUTH[i].region, n)) continue;
		if (*p == '*') return true;
		/* The whole name, between its spaces */
		while (l > n && (p = strstr(p, zone + n))) {
			if (p[-1] == ' ' && p[l - n] == ' ' && !strchr(zone, ' ')) return true;
			p++;
		}
		return false;
	}
	return false;
}
