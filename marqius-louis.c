/*
 * marqius-louis: liblouis behind a pipe, for the marqius programs that cannot open a library
 * themselves (the static Linux program, the Docker images). marqius starts it once, writes
 * requests to its standard input and reads the answers from its standard output.
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 the marqius authors. See LICENSE beside this file.
 *
 * It carries liblouis (https://liblouis.io), the open braille translator, which is under the GNU
 * Lesser General Public License 2.1 or later; its braille tables are under their own licences, each
 * named in the table itself. `marqius-louis --notices` prints them.
 *
 * Build:   ./build.sh                 liblouis built from its release, linked in, the tables in
 *                                     dist/tables beside the program (see README.md)
 *          cc -O2 -o marqius-louis marqius-louis.c -llouis     against an installed liblouis
 * Put it:  beside the marqius program, in ~/.marqius/braille/, on PATH, or name it in
 *          MARQIUS_LOUIS_HELPER. A tables/ folder beside it is where its tables are looked for
 *          first, then wherever liblouis was built to look.
 *
 * Every number is a little-endian 32-bit integer unless said; a string is its length then its
 * bytes. A request is one byte naming it, then its fields:
 *
 *   'V'                                    -> 0, version string, liblouis's character size
 *   'K' table                              -> 0 | 1 message          (can the table be loaded)
 *   'C' table entry                        -> 0 | 1 message          (an entry added to it)
 *   'E' table class                        -> 0, typeform bits       (an emphasis class's bits)
 *   'T' table mode n chars[n] forms[n]     -> 0 m cells[m] from[m]   (forms are 16-bit)
 *   'B' table mode n cells[n]              -> 0 m chars[m]
 *
 * An error answers 1 and a message (with what liblouis said). A malformed request ends the
 * program with status 2.
 */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <liblouis/liblouis.h>

#define MARQIUS_LOUIS_VERSION "1.0.0"

static const char NOTICES[] =
	"marqius-louis " MARQIUS_LOUIS_VERSION ": liblouis behind a pipe, for marqius braille.\n"
	"Copyright (c) 2026 the marqius authors. MIT licence (LICENSE beside this program).\n"
	"\n"
	"It carries liblouis %s (https://liblouis.io), the open braille translator, under the GNU\n"
	"Lesser General Public License 2.1 or later. liblouis's source: https://github.com/liblouis/liblouis\n"
	"(the release named above). Its braille tables, in tables/ beside this program, are under their\n"
	"own licences, most the LGPL 2.1 or later; each table names its licence in its first lines.\n"
	"To use another liblouis, build this program again from its source against it (README.md).\n";

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* The folder this program is in: from /proc/self/exe where there is one, else from argv[0]. */
static int own_folder(const char *argv0, char *out, size_t size) {
	char path[PATH_MAX];
	ssize_t n = readlink("/proc/self/exe", path, sizeof path - 1);
	if (n > 0) {
		path[n] = 0;
	} else if (argv0 == NULL || realpath(argv0, path) == NULL) {
		return 0;
	}
	char *slash = strrchr(path, '/');
	if (slash == NULL) {
		return 0;
	}
	*slash = 0;
	if (strlen(path) + 1 > size) {
		return 0;
	}
	strcpy(out, path);
	return 1;
}

/* The tables beside this program, first on liblouis's search path (LOUIS_TABLEPATH, a list split
 * by commas). */
static void tables_beside(const char *argv0) {
	char folder[PATH_MAX], tables[PATH_MAX + 16];
	struct stat st;
	if (!own_folder(argv0, folder, sizeof folder)) {
		return;
	}
	snprintf(tables, sizeof tables, "%s/tables", folder);
	if (stat(tables, &st) != 0 || !S_ISDIR(st.st_mode) || strchr(tables, ',') != NULL) {
		return;
	}
	const char *old = getenv("LOUIS_TABLEPATH");
	if (old != NULL && *old) {
		size_t n = strlen(tables) + strlen(old) + 2;
		char *both = malloc(n);
		if (both == NULL) {
			return;
		}
		snprintf(both, n, "%s,%s", tables, old);
		setenv("LOUIS_TABLEPATH", both, 1);
		free(both);
	} else {
		setenv("LOUIS_TABLEPATH", tables, 1);
	}
}

static char said[4096];
static size_t said_len;

static void EXPORT_CALL heard(logLevels level, const char *message) {
	if (level < LOU_LOG_ERROR || message == NULL) {
		return;
	}
	size_t n = strlen(message);
	if (said_len + n + 3 < sizeof said) {
		if (said_len > 0) {
			said[said_len++] = ';';
			said[said_len++] = ' ';
		}
		memcpy(said + said_len, message, n);
		said_len += n;
		said[said_len] = 0;
	}
}

static int get(void *p, size_t n) {
	return fread(p, 1, n, stdin) == n;
}

static int get32(uint32_t *v) {
	unsigned char b[4];
	if (!get(b, 4)) {
		return 0;
	}
	*v = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
	return 1;
}

static char *get_string(void) {
	uint32_t n;
	if (!get32(&n) || n > (1u << 20)) {
		return NULL;
	}
	char *s = malloc((size_t)n + 1);
	if (s == NULL || !get(s, n)) {
		free(s);
		return NULL;
	}
	s[n] = 0;
	return s;
}

static void put(const void *p, size_t n) {
	fwrite(p, 1, n, stdout);
}

static void put32(uint32_t v) {
	unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)};
	put(b, 4);
}

static void put_string(const char *s) {
	uint32_t n = (uint32_t)strlen(s);
	put32(n);
	put(s, n);
}

static void fail(const char *what) {
	char message[4300];
	snprintf(message, sizeof message, "%s%s%s", what, said_len ? ": " : "", said);
	put32(1);
	put_string(message);
}

int main(int argc, char **argv) {
	if (argc > 1 && strcmp(argv[1], "--version") == 0) {
		printf("marqius-louis %s (liblouis %s, characters of %d bytes)\n", MARQIUS_LOUIS_VERSION, lou_version(), lou_charSize());
		return 0;
	}
	if (argc > 1 && strcmp(argv[1], "--notices") == 0) {
		printf(NOTICES, lou_version());
		return 0;
	}
	if (argc > 1) {
		fprintf(stderr, "marqius-louis: marqius starts this program itself; by hand it takes --version or --notices\n");
		return 2;
	}
	tables_beside(argc > 0 ? argv[0] : NULL);
	lou_registerLogCallback(heard);
	lou_setLogLevel(LOU_LOG_ERROR);
	for (;;) {
		int op = getchar();
		if (op == EOF) {
			return 0;
		}
		said_len = 0;
		said[0] = 0;
		switch (op) {
		case 'V': {
			put32(0);
			put_string(lou_version());
			put32((uint32_t)lou_charSize());
			break;
		}
		case 'K': {
			char *table = get_string();
			if (table == NULL) {
				return 2;
			}
			if (lou_checkTable(table)) {
				put32(0);
			} else {
				fail("liblouis cannot load the table");
			}
			free(table);
			break;
		}
		case 'C': {
			char *table = get_string();
			char *entry = get_string();
			if (table == NULL || entry == NULL) {
				return 2;
			}
			if (lou_compileString(table, entry)) {
				put32(0);
			} else {
				fail("liblouis would not add the entry");
			}
			free(table);
			free(entry);
			break;
		}
		case 'E': {
			char *table = get_string();
			char *name = get_string();
			if (table == NULL || name == NULL) {
				return 2;
			}
			formtype f = lou_getTypeformForEmphClass(table, name);
			put32(0);
			put32((uint32_t)f);
			free(table);
			free(name);
			break;
		}
		case 'T':
		case 'B': {
			char *table = get_string();
			uint32_t mode, n;
			if (table == NULL || !get32(&mode) || !get32(&n) || n > (1u << 24)) {
				return 2;
			}
			widechar *in = malloc(sizeof(widechar) * ((size_t)n + 1));
			formtype *forms = calloc((size_t)n + 1, sizeof(formtype));
			if (in == NULL || forms == NULL) {
				return 2;
			}
			for (uint32_t i = 0; i < n; i++) {
				uint32_t c;
				if (!get32(&c)) {
					return 2;
				}
				in[i] = (widechar)c;
			}
			if (op == 'T') {
				for (uint32_t i = 0; i < n; i++) {
					unsigned char b[2];
					if (!get(b, 2)) {
						return 2;
					}
					forms[i] = (formtype)(b[0] | b[1] << 8);
				}
			}
			size_t cap = (size_t)n * 4 + 64;
			int answered = 0;
			for (int attempt = 0; attempt < 6 && !answered; attempt++) {
				widechar *out = malloc(sizeof(widechar) * cap);
				int *from = malloc(sizeof(int) * cap);
				formtype *tf = calloc(cap > n ? cap : n, sizeof(formtype));
				if (out == NULL || from == NULL || tf == NULL) {
					return 2;
				}
				memcpy(tf, forms, sizeof(formtype) * n);
				int inlen = (int)n, outlen = (int)cap, ok;
				if (op == 'T') {
					ok = lou_translate(table, in, &inlen, out, &outlen, tf, NULL, NULL, from, NULL, (int)mode);
				} else {
					ok = lou_backTranslateString(table, in, &inlen, out, &outlen, NULL, NULL, (int)mode);
				}
				if (!ok) {
					fail(op == 'T' ? "liblouis could not translate" : "liblouis could not read braille back");
					answered = 1;
				} else if ((uint32_t)inlen >= n) {
					put32(0);
					put32((uint32_t)outlen);
					for (int i = 0; i < outlen; i++) {
						put32((uint32_t)out[i]);
					}
					if (op == 'T') {
						for (int i = 0; i < outlen; i++) {
							put32((uint32_t)(from[i] < 0 ? 0 : from[i]));
						}
					}
					answered = 1;
				} else {
					/* (the output ran out of room before the input did) */
					cap *= 2;
				}
				free(out);
				free(from);
				free(tf);
			}
			if (!answered) {
				fail("the braille would not fit");
			}
			free(table);
			free(in);
			free(forms);
			break;
		}
		default:
			return 2;
		}
		fflush(stdout);
	}
}
