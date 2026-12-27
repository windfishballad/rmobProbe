/*
 * rmobprobe.h - probing of reset mobility tablebases (.rmob, .dto and .xtra files made by rmobTB)
 *
 * Can be included from C or C++. rmob_init and rmob_free must not run at the same time as anything else, the probe
 * functions can be called from any number of threads.
 *
 * SCORES are from the point of view of the side to play, from -127 to 127, higher is better:
 *    127  delivers mate              -127  gets mated
 *    126  delivers stalemate         -126  gets stalemated
 *    s>0  secures a reset mobility of (127 - s) / 2, for instance 102 is G12.5
 *    s<0  concedes a reset mobility of (127 + s) / 2, for instance -102 is -G12.5
 *      0  draw
 * A side to play with n legal moves concedes G n if it is in check and G n.5 otherwise.
 *
 * DTO is the number of moves of the side which benefits from the score until this score is there for good. Moves made before
 * and after resets are added up. It is 0 only if the score is the current accrual and nobody can undo it any more.
 * How moves with the same score are chosen is described with RmobOutcome below, and in the README of rmobTB.
 */

#ifndef RMOBPROBE_H_
#define RMOBPROBE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__GNUC__)
#define RMOB_API __attribute__((visibility("default")))
#else
#define RMOB_API
#endif

#define RMOB_MAX_PIECES 6
#define RMOB_MAX_ACCRUAL 125

/* Squares are numbered a1 = 0, b1 = 1, ..., h8 = 63, as in Stockfish */

typedef struct RmobPosition
{
	uint64_t white, black; /* occupied by each side */
	uint64_t kings, queens, rooks, bishops, knights, pawns; /* both sides */
	int black_to_play; /* 0 or 1 */
	int ep_square; /* square behind a pawn which has just moved by two squares, 0 or 64 if none */
	int castling; /* anything but 0 if a castling right is left: such positions are not in the tables */
} RmobPosition;

/*
 * Outcome with best play, for the side to play. An accrual is held if the score is this accrual or something worse for the side which has secured it: the
 * other side then has to undo it, by a reset or by obtaining something better. Between moves leading to the same score:
 * - If the side which benefits from the score can force the end by itself (forced), it takes the shortest dto and the other side the longest one
 * - Otherwise, if an accrual is held, the other side undoes it as fast as possible without giving a forced end, and the side which holds it delays this as
 *   long as possible. If this can't be done without giving a forced end (yields), it is undone as fast as possible, both sides wanting it, or if it can't
 *   be undone at all before (gives_up) a forced end is given as fast as possible. With equal
 *   times, the side which benefits takes the shortest dto and the other side the longest one
 * - Otherwise, the side which benefits takes the shortest dto, and the other side the longest one among the moves which don't give a forced end
 */
typedef struct RmobOutcome
{
	int rmob; /* score */
	int dto; /* distance: moves of the side which benefits from the score until it is there for good. 0 if it already is */
	int hold; /* plies until the accrual held is undone, or until a forced end is given if gives_up is 1. 0 if this can't be or if no accrual is held.
	             If forced is 1, only tells how long the accrual could be kept while still being able to force the end */
	int forced; /* 1 if the side which benefits from the score can force the end within dto of its moves, whatever the other side does */
	int yields; /* 1 if the accrual held can only be undone by giving a forced end */
	int gives_up; /* 1 if yields is 1 and this forced end has to be given before the accrual is undone */
} RmobOutcome;

/*
 * Opens all the tables found in a list of folders separated by ':'. The three kinds of files can be in different folders.
 * Replaces the tables opened by a previous call. Returns the number of pieces of the largest table, 0 if there is none.
 */
RMOB_API int rmob_init(const char* paths);

RMOB_API void rmob_free(void);

/*
 * The probe functions return 1 on success, and 0 without changing the results if the position is not covered: missing or
 * corrupted file, too many pieces, castling rights, illegal position.
 */

/* Score of a position right after a reset (capture or pawn move). Uses the .rmob file. */
RMOB_API int rmob_probe(const RmobPosition* position, int* rmob);

/* Score and distance to outcome of a position right after a reset. Uses the .rmob and .dto files. */
RMOB_API int rmob_probe_dto(const RmobPosition* position, int* rmob, int* dto);

/*
 * Score and distance to outcome of a position reached with an accrual, the best mobility obtained by either side since the
 * last reset. Uses the .xtra and .rmob files, and also the .dto file if dto is needed.
 * dto can be NULL if it is not needed, the .dto file is not used then. If the score is the accrual, dto is 0 if nobody can change it any more.
 * Otherwise the accrual can still be undone, and has to be obtained again.
 *
 * accrual is on the same scale as the scores, from the point of view of the side to play: positive if the side to play has
 * secured it, negative if it has conceded it, 0 if there is none, and no more than RMOB_MAX_ACCRUAL in absolute value.
 * The mobility of the probed position itself does not need to be included, the tables take care of it.
 *
 * To maintain it: start from 0 at each reset. In each position (including the first one after the reset), if the side to
 * play has n < 64 legal moves, let c = 127 - 2 * n - (in check ? 0 : 1), and if c > |accrual| then accrual = -c. Change its sign after
 * each move. If a legal en passant capture is available the last move was a reset, so accrual has to be 0.
 */
RMOB_API int rmob_probe_seasoned(const RmobPosition* position, int accrual, int* rmob, int* dto);

/* Same with the full outcome, which is needed to choose a move. Uses the three files. */
RMOB_API int rmob_probe_outcome(const RmobPosition* position, int accrual, RmobOutcome* outcome);

/*
 * To choose a move, let accrual be the current one for the side to play, including the mobility of the position (-c if c > |accrual|, see above).
 * For each move, probe the position after it, with accrual 0 if it is a reset and -accrual otherwise, and get the outcome of the move with
 * rmob_after_move. rmob_best then finds the best one.
 */

/* What a side to play with this number of legal moves concedes: c above, or 0. */
RMOB_API int rmob_mobility(int moves, int in_check);

/* Outcome of a move, from the one of the position after it. conceded is the rmob_mobility of this position, not used if the move is a reset. */
RMOB_API void rmob_after_move(const RmobOutcome* child, int reset, int conceded, int accrual, RmobOutcome* outcome);

/* Index of the best of n > 0 outcomes of moves. If position is not NULL, it is set to the outcome of the position. */
RMOB_API int rmob_best(const RmobOutcome* moves, int n, int accrual, RmobOutcome* position);

#ifdef __cplusplus
}
#endif

#endif /* RMOBPROBE_H_ */
