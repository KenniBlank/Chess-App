#include "ChessEngine.hpp"

/* Generate Moves Section */
uint64_t ChessEngine::generatePawnMoves(uint8_t square) {
	uint64_t validMoves = 0;
	uint8_t pieceDetails = PieceDetails(square);
	uint8_t pieceColor = GET_PIECE_COLOR(pieceDetails);

	int idx = square - 1;
	int row = idx / 8;
	int col = idx % 8;

	int direction = (pieceColor == WHITE) ? 1 : -1;
	int startRank = (pieceColor == WHITE) ? 1 : 6;

	// Single square advance
	int nextRow = row + direction;
	if (nextRow >= 0 && nextRow < 8) {
		uint8_t targetSquare = (nextRow * 8 + col) + 1;

		if (PieceDetails(targetSquare) == EMPTY) {
			validMoves |= (1ULL << (targetSquare - 1));

			// Double square advance from starting rank
			if (row == startRank) {
				int doubleRow = row + (2 * direction);
				uint8_t doubleTargetSquare = (doubleRow * 8 + col) + 1;

				if (PieceDetails(doubleTargetSquare) == EMPTY) {
					validMoves |= (1ULL << (doubleTargetSquare - 1));
				}
			}
		}
	}

	// Standard diagonal captures
	int captureCols[2] = {col - 1, col + 1};
	for (int i = 0; i < 2; i++) {
		int targetCol = captureCols[i];
		if (targetCol >= 0 && targetCol < 8 && nextRow >= 0 && nextRow < 8) {
			uint8_t targetSquare = (nextRow * 8 + targetCol) + 1;
			uint8_t targetPieceDetails = PieceDetails(targetSquare);

			if (targetPieceDetails != EMPTY && GET_PIECE_COLOR(targetPieceDetails) != pieceColor) {
				validMoves |= (1ULL << (targetSquare - 1));
			}
		}
	}

	// En Passant target verification
	if (enPasantSquare != 0) {
		int epIdx = enPasantSquare - 1;
		int epRow = epIdx / 8;
		int epCol = epIdx % 8;

		if (epRow == nextRow) {
			if (epCol == col - 1 || epCol == col + 1) {
				validMoves |= (1ULL << (enPasantSquare - 1));
			}
		}
	}

	return validMoves;
}

uint64_t ChessEngine::generateRookMoves(uint8_t square) {
	uint64_t validMoves = 0;
	uint8_t pieceColor = GET_PIECE_COLOR(PieceDetails(square));

	int idx = square - 1;
	int row = idx / 8;
	int col = idx % 8;

	int directions[4][2] = {
		// Up, Down, Left, Right
		{-1,  0},
		{ 1,  0},
		{ 0, -1},
		{ 0,  1}
	};

	// Algo: Basically, recursively search in said direction until you hit edge or board or some other piece
	for (int i = 0; i < 4; i++) {
		int dRow = directions[i][0];
		int dCol = directions[i][1];

		int newRow = row + dRow;
		int newCol = col + dCol;

		// Slide along the ray
		while (newRow >= 0 && newRow < 8 && newCol >= 0 && newCol < 8) {
			uint8_t targetSquare = (newRow * 8 + newCol) + 1;
			uint8_t targetPieceDetails = PieceDetails(targetSquare);
			uint8_t targetPieceType = GET_PIECE_TYPE(targetPieceDetails);

			if (targetPieceType == EMPTY) {
				validMoves |= (1ULL << (targetSquare - 1));
			} else {
				// Hit a piece: check if it's an enemy piece to allow capture
				uint8_t targetPieceColor = GET_PIECE_COLOR(targetPieceDetails);
				if (targetPieceColor != pieceColor) {
					validMoves |= (1ULL << (targetSquare - 1));
				}
				break; // Blocked! Stop sliding in this direction
			}

			newRow += dRow;
			newCol += dCol;
		}
	}
	return validMoves;
}

uint64_t ChessEngine::generateKnightMoves(uint8_t square) {
	uint64_t validMoves = 0;

	uint8_t pieceColor = GET_PIECE_COLOR(PieceDetails(square));

	// Convert 1-based flat square [1, 64] to 0-based 2D coordinates [0, 7]
	int idx = square - 1;
	int row = idx / 8;
	int col = idx % 8;

	// All possible knight moves (relative offsets)
	int knightOffsets[8][2] = {
		{-2, -1}, {-2, +1},
		{-1, -2}, {-1, +2},
		{+1, -2}, {+1, +2},
		{+2, -1}, {+2, +1}
	};

	for (int i = 0; i < 8; i++) {
		int newRow = row + knightOffsets[i][0];
		int newCol = col + knightOffsets[i][1];

		// Boundary check: Ensure destination is on the 8x8 board
		if (newRow >= 0 && newRow < 8 && newCol >= 0 && newCol < 8) {
			// Convert 2D coordinates back to 1-based flat square index
			uint8_t targetSquare = (newRow * 8 + newCol) + 1;

			uint8_t targetPieceDetails = PieceDetails(targetSquare);
			uint8_t targetPieceType = GET_PIECE_TYPE(targetPieceDetails);
			uint8_t targetPieceColor = GET_PIECE_COLOR(targetPieceDetails);
			if (targetPieceType == EMPTY || targetPieceColor != pieceColor) {
				validMoves |= (1ULL << (targetSquare - 1));
			}
		}
	}

	return validMoves;
}

uint64_t ChessEngine::generateBishopMoves(uint8_t square) {
	uint64_t validMoves = 0;
	uint8_t pieceColor = GET_PIECE_COLOR(PieceDetails(square));

	// Convert 1-based flat square [1, 64] to 0-based 2D coordinates [0, 7]
	int idx = square - 1;
	int row = idx / 8;
	int col = idx % 8;

	// 4 Diagonal directions: {row_offset, col_offset}
	int directions[4][2] = {
		{-1, -1}, // Top-Left
		{-1,  1}, // Top-Right
		{ 1, -1}, // Bottom-Left
		{ 1,  1}  // Bottom-Right
	};

	for (int i = 0; i < 4; i++) {
		int dRow = directions[i][0];
		int dCol = directions[i][1];

		int newRow = row + dRow;
		int newCol = col + dCol;

		// Slide along the ray
		while (newRow >= 0 && newRow < 8 && newCol >= 0 && newCol < 8) {
			uint8_t targetSquare = (newRow * 8 + newCol) + 1;
			uint8_t targetPieceDetails = PieceDetails(targetSquare);
			uint8_t targetPieceType = GET_PIECE_TYPE(targetPieceDetails);

			if (targetPieceType == EMPTY) {
				validMoves |= (1ULL << (targetSquare - 1));
			} else {
				// Hit a piece: check if it's an enemy piece to allow capture
				uint8_t targetPieceColor = GET_PIECE_COLOR(targetPieceDetails);
				if (targetPieceColor != pieceColor) {
					validMoves |= (1ULL << (targetSquare - 1));
				}
				break; // Blocked! Stop sliding in this direction
			}

			newRow += dRow;
			newCol += dCol;
		}
	}

	return validMoves;
}

uint64_t ChessEngine::generateQueenMoves(uint8_t square) {
	return generateBishopMoves(square) | generateRookMoves(square);
}

uint64_t ChessEngine::generateKingMoves(uint8_t square) {
	uint64_t validMoves = 0;
	uint8_t pieceDetails = PieceDetails(square);
	uint8_t pieceColor = GET_PIECE_COLOR(pieceDetails);
	uint8_t enemyColor = (pieceColor == WHITE) ? BLACK : WHITE;

	int idx = square - 1;
	int row = idx / 8;
	int col = idx % 8;

	// Standard 8 directions for standard King movement
	int kingOffsets[8][2] = {
		{-1, -1}, {-1, 0}, {-1, 1},
		{ 0, -1},          { 0, 1},
		{ 1, -1}, { 1, 0}, { 1, 1}
	};

	for (int i = 0; i < 8; i++) {
		int newRow = row + kingOffsets[i][0];
		int newCol = col + kingOffsets[i][1];

		if (newRow >= 0 && newRow < 8 && newCol >= 0 && newCol < 8) {
			uint8_t targetSquare = (newRow * 8 + newCol) + 1;
			uint8_t targetPiece = PieceDetails(targetSquare);

			if (targetPiece == EMPTY || GET_PIECE_COLOR(targetPiece) != pieceColor) {
				validMoves |= (1ULL << (targetSquare - 1));
			}
		}
	}

	// Check if king is actively being attached
	if (!isKingAttached(square, enemyColor)) {
		// Castling moves: checks path emptiness and active rights
		// Redundancy of checking cause, I am already checking during setting flags for this but still good to have double safe guard, subject to change later on.
		if (pieceColor == WHITE && square == 5) {
			// Kingside Castling
			if (whiteCanCastleKingSide && PieceDetails(6) == EMPTY && PieceDetails(7) == EMPTY) {
				validMoves |= (1ULL << 6); // Targets Square 7 (g1)
			}

			// Queenside Castling
			if (whiteCanCastleQueenSide && PieceDetails(4) == EMPTY && PieceDetails(3) == EMPTY && PieceDetails(2) == EMPTY) {
				validMoves |= (1ULL << 2); // Targets Square 3 (c1)
			}
		} else if (pieceColor == BLACK && square == 61) {
			// Kingside Castling
			if (blackCanCastleKingSide && PieceDetails(62) == EMPTY && PieceDetails(63) == EMPTY) {
				validMoves |= (1ULL << 62); // Targets Square 63 (g8)
			}

			// Queenside Castling
			if (blackCanCastleQueenSide && PieceDetails(60) == EMPTY && PieceDetails(59) == EMPTY && PieceDetails(58) == EMPTY) {
				validMoves |= (1ULL << 58); // Targets Square 59 (c8)
			}
		}
	}

	return validMoves;
}

// Chess960: (Logic implemented but I have to modify engine for this to work properly, maybe later) TODO, the code however is solid!
// 	// Lambda: Check if path is empty
// 	auto isPathClear = [&](uint8_t kStart, uint8_t kDest, uint8_t rStart, uint8_t rDest) {
// 		int minPath = std::min({(int)kStart, (int)kDest, (int)rStart, (int)rDest});
// 		int maxPath = std::max({(int)kStart, (int)kDest, (int)rStart, (int)rDest});
// 		for (int s = minPath; s <= maxPath; ++s) {
// 			if (s != kStart && s != rStart && PieceDetails(s) != EMPTY) {
// 				return false;
// 			}
// 		}
// 		return true;
// 	};

// 	// Lambda: Find the castling rook dynamically
// 	auto findRook = [&](bool isKingside) -> uint8_t {
// 		uint8_t startSq = (pieceColor == WHITE) ? 1 : 57; // a1 or a8
// 		uint8_t endSq = (pieceColor == WHITE) ? 8 : 64;   // h1 or h8
// 		uint8_t targetRook = ROOK | pieceColor;

// 		if (isKingside) {
// 			for (uint8_t s = endSq; s >= startSq; s--) { // Scan right-to-left
// 				if (PieceDetails(s) == targetRook) return s;
// 			}
// 		} else {
// 			for (uint8_t s = startSq; s <= endSq; s++) { // Scan left-to-right
// 				if (PieceDetails(s) == targetRook) return s;
// 			}
// 		}
// 		return 0;
// 	};

// 	if (!isKingAttached(square, enemyColor)) {
// 		if (pieceColor == WHITE) {
// 			if (whiteCanCastleKingSide) {
// 				uint8_t rSq = findRook(true);
// 				if (rSq != 0 && isPathClear(square, 7, rSq, 6)) validMoves |= (1ULL << (rSq - 1));
// 			}
// 			if (whiteCanCastleQueenSide) {
// 				uint8_t rSq = findRook(false);
// 				if (rSq != 0 && isPathClear(square, 3, rSq, 4)) validMoves |= (1ULL << (rSq - 1));
// 			}
// 		} else {
// 			if (blackCanCastleKingSide) {
// 				uint8_t rSq = findRook(true);
// 				if (rSq != 0 && isPathClear(square, 63, rSq, 62)) validMoves |= (1ULL << (rSq - 1));
// 			}
// 			if (blackCanCastleQueenSide) {
// 				uint8_t rSq = findRook(false);
// 				if (rSq != 0 && isPathClear(square, 59, rSq, 60)) validMoves |= (1ULL << (rSq - 1));
// 			}
// 		}
// 	}

// 	return validMoves;
// }