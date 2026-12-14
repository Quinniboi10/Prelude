#pragma once

#include "../external/singularity/src/move.h"

// Uses the swap-off algorithm, code from Stockfish
// Returns true if the move gains at least 
bool see(chess::Board& b, chess::Move m, int threshold);
