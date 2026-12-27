/*
 * main.c - command line tool to probe reset mobility tablebases
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rmobprobe.h"

#define DEFAULT_PATH "/mnt/ssd-0/rMob:/mnt/ssd-1/dto:/mnt/ssd-1/xtra"

static int parseFen(const char* fen, RmobPosition* p)
{
	char board[100], side[4], castling[8] = "-", ep[4] = "-";
	int rank = 7, file = 0;

	memset(p, 0, sizeof(*p));
	if(sscanf(fen, "%99s %3s %7s %3s", board, side, castling, ep) < 2)
		return 0;

	for(const char* c = board; *c; c++)
	{
		if(*c == '/')
		{
			if((file != 8) || !rank--)
				return 0;
			file = 0;
		}
		else if((*c >= '1') && (*c <= '8'))
			file += *c - '0';
		else
		{
			uint64_t square = file < 8 ? (uint64_t) 1 << (8 * rank + file) : 0;
			switch(tolower((unsigned char) *c))
			{
			case 'k': p->kings |= square; break;
			case 'q': p->queens |= square; break;
			case 'r': p->rooks |= square; break;
			case 'b': p->bishops |= square; break;
			case 'n': p->knights |= square; break;
			case 'p': p->pawns |= square; break;
			default: return 0;
			}
			if(isupper((unsigned char) *c))
				p->white |= square;
			else
				p->black |= square;
			file++;
		}
		if(file > 8)
			return 0;
	}

	if(rank || (file != 8) || (strcmp(side, "w") && strcmp(side, "b")))
		return 0;

	p->black_to_play = side[0] == 'b';
	p->castling = strcmp(castling, "-") != 0;

	if(strcmp(ep, "-"))
	{
		if((ep[0] < 'a') || (ep[0] > 'h') || ((ep[1] != '3') && (ep[1] != '6')) || ep[2])
			return 0;
		p->ep_square = 8 * (ep[1] - '1') + ep[0] - 'a';
	}
	return 1;
}

/* Reads an accrual either as a mobility (G12.5, -G7.0) or as a score (102, -113) */

static int parseAccrual(const char* text, int* accrual)
{
	int sign = 1;
	char* end;
	const char* c = text;

	if((*c == '-') || (*c == '+'))
		sign = *c++ == '-' ? -1 : 1;

	if(toupper((unsigned char) *c) == 'G')
	{
		double doubled = 2 * strtod(++c, &end);
		if((end == c) || *end || !(doubled >= 2) || (doubled > 126) || (doubled != (int) doubled))
			return 0;
		*accrual = sign * (127 - (int) doubled);
		return 1;
	}

	long value = strtol(c, &end, 10);
	if(!isdigit((unsigned char) *c) || *end || (value > RMOB_MAX_ACCRUAL))
		return 0;
	*accrual = sign * (int) value;
	return 1;
}

static const char* format(int rmob, char* buffer, size_t size)
{
	int doubled = 127 - abs(rmob);
	const char* name = doubled == 0 ? " (mate)" : doubled == 1 ? " (stalemate)" : "";

	if(!rmob)
		snprintf(buffer, size, "draw");
	else
		snprintf(buffer, size, "%sG%d.%d%s", rmob < 0 ? "-" : "", doubled / 2, doubled % 2 ? 5 : 0, name);
	return buffer;
}

static int probe(const char* fen, const char* accrualText)
{
	RmobPosition p;
	int rmob, accrual = 0;
	char text[32];

	if(!parseFen(fen, &p))
	{
		fprintf(stderr, "Invalid FEN: %s\n", fen);
		return 0;
	}
	if(accrualText && !parseAccrual(accrualText, &accrual))
	{
		fprintf(stderr, "Invalid accrual: %s\n", accrualText);
		return 0;
	}

	RmobOutcome outcome;
	int ok = rmob_probe_outcome(&p, accrual, &outcome);

	if(ok)
	{
		printf("rmob %s score %d dto %d", format(outcome.rmob, text, sizeof(text)), outcome.rmob, outcome.dto);
		if(outcome.hold && !outcome.forced) /* otherwise it is not a part of the line */
			printf(" hold %d", outcome.hold);
		if(!outcome.forced)
			printf(outcome.gives_up ? " not forced, gives up" : outcome.yields ? " not forced, yields" : " not forced");
		printf("\n");
	}
	else if((ok = rmob_probe_seasoned(&p, accrual, &rmob, NULL))) /* no .dto file */
		printf("rmob %s score %d\n", format(rmob, text, sizeof(text)), rmob);

	if(!ok)
		printf("not found\n");
	return ok;
}

static void usage(const char* name)
{
	fprintf(stderr, "Usage: %s [-p folders] [\"FEN\" [accrual]]\n\n"
			"folders   where the .rmob, .dto and .xtra files are, separated by ':'\n"
			"          (default: RMOB_PATH if it is set, otherwise %s)\n"
			"accrual   best mobility since the last reset, for the side to play: G12.5 if it has secured it, -G12.5 if it has\n"
			"          conceded it. Leave it out for a position right after a reset\n\n"
			"Without a FEN, reads one position per line from the standard input: FEN, or FEN;accrual\n", name, DEFAULT_PATH);
}

int main(int argc, char** argv)
{
	const char* paths = getenv("RMOB_PATH");
	int i = 1;

	if((argc > 2) && !strcmp(argv[1], "-p"))
	{
		paths = argv[2];
		i = 3;
	}
	if((argc > i + 2) || ((argc > i) && (argv[i][0] == '-')))
	{
		usage(argv[0]);
		return 2;
	}
	if(!paths)
		paths = DEFAULT_PATH;
	if(!rmob_init(paths))
	{
		fprintf(stderr, "No table found in %s\n", paths);
		return 1;
	}

	int ok = 1;
	if(argc > i)
		ok = probe(argv[i], argc > i + 1 ? argv[i + 1] : NULL);
	else
	{
		char line[256];
		while(fgets(line, sizeof(line), stdin))
		{
			line[strcspn(line, "\r\n")] = '\0';
			char* accrual = strchr(line, ';');
			if(accrual)
			{
				*accrual++ = '\0';
				while(*accrual == ' ')
					accrual++;
			}
			if(line[0])
				ok &= probe(line, accrual);
			fflush(stdout);
		}
	}

	rmob_free();
	return ok ? 0 : 1;
}
