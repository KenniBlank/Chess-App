#include "ChessEngine.hpp"

#include <cstring>
#include <sstream>

bool ChessEngine::isKingAttached(int square, uint8_t enemyColor) {
	int idx = square - 1;
	int row = idx / 8;
	int col = idx % 8;

	// 1. Check for Knight attacks
	int knightOffsets[8][2] = {
		{-2, -1}, {-2, 1}, {-1, -2}, {-1, 2},
		{1, -2},  {1, 2},  {2, -1},  {2, 1}
	};
	for (int i = 0; i < 8; i++) {
		int r = row + knightOffsets[i][0];
		int c = col + knightOffsets[i][1];
		if (r >= 0 && r < 8 && c >= 0 && c < 8) {
			uint8_t p = PieceDetails(r * 8 + c + 1);
			if (GET_PIECE_TYPE(p) == KNIGHT && GET_PIECE_COLOR(p) == enemyColor) {
				return true;
			}
		}
	}

	// 2. Check for straight-line attacks (Rooks / Queens)
	int rookDirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
	for (int i = 0; i < 4; i++) {
		int r = row + rookDirs[i][0];
		int c = col + rookDirs[i][1];
		while (r >= 0 && r < 8 && c >= 0 && c < 8) {
			uint8_t p = PieceDetails(r * 8 + c + 1);
			if (p != EMPTY) {
				if (GET_PIECE_COLOR(p) == enemyColor &&
					(GET_PIECE_TYPE(p) == ROOK || GET_PIECE_TYPE(p) == QUEEN)) {
						return true;
					}
				break; // Blocked by another piece
			}
			r += rookDirs[i][0];
			c += rookDirs[i][1];
		}
	}

	// 3. Check for diagonal attacks (Bishops / Queens)
	int bishopDirs[4][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
	for (int i = 0; i < 4; i++) {
		int r = row + bishopDirs[i][0];
		int c = col + bishopDirs[i][1];
		while (r >= 0 && r < 8 && c >= 0 && c < 8) {
			uint8_t p = PieceDetails(r * 8 + c + 1);
			if (p != EMPTY) {
				if (GET_PIECE_COLOR(p) == enemyColor &&
					(GET_PIECE_TYPE(p) == BISHOP || GET_PIECE_TYPE(p) == QUEEN)) {
						return true;
					}
				break; // Blocked by another piece
			}
			r += bishopDirs[i][0];
			c += bishopDirs[i][1];
		}
	}

	// 4. Check for Pawn attacks
	// Enemy white pawns attack from the row below (row - 1); black pawns attack from above (row + 1)
	int pawnRow = (enemyColor == WHITE) ? row - 1 : row + 1;
	if (pawnRow >= 0 && pawnRow < 8) {
		int pawnCols[2] = {col - 1, col + 1};
		for (int i = 0; i < 2; i++) {
			int pCol = pawnCols[i];
			if (pCol >= 0 && pCol < 8) {
				uint8_t p = PieceDetails(pawnRow * 8 + pCol + 1);
				if (GET_PIECE_TYPE(p) == PAWN && GET_PIECE_COLOR(p) == enemyColor) {
					return true;
				}
			}
		}
	}

	// 5. Check for adjacent enemy King attacks
	for (int dr = -1; dr <= 1; dr++) {
		for (int dc = -1; dc <= 1; dc++) {
			if (dr == 0 && dc == 0) continue;
			int r = row + dr;
			int c = col + dc;
			if (r >= 0 && r < 8 && c >= 0 && c < 8) {
				uint8_t p = PieceDetails(r * 8 + c + 1);
				if (GET_PIECE_TYPE(p) == KING && GET_PIECE_COLOR(p) == enemyColor) {
					return true;
				}
			}
		}
	}

	return false;
}

bool ChessEngine::hasLegalMoves(uint8_t color) {
	for (uint8_t i = 1; i <= 64; ++i) {
		uint8_t pieceDetails = PieceDetails(i);
		// Skip empty squares and enemy pieces
		if (GET_PIECE_TYPE(pieceDetails) == EMPTY || GET_PIECE_COLOR(pieceDetails) != color) {
			continue;
		}

		// If any piece has at least one valid move, the player can move
		if (getValidMoves(i) != 0) {
			return true;
		}
	}
	return false;
}

uint16_t ChessEngine::moveDetails(int from, int to) {
	// TODO: Created so that in future networking can happen
	if (from == to || from < 1 || from > 64 || to < 1 || to > 64) {
		return FLAG_INVALID;
	}

	uint8_t fromDetails = PieceDetails(from);
	uint8_t toDetails = PieceDetails(to);

	if (GET_PIECE_TYPE(fromDetails) == EMPTY) {
		return FLAG_INVALID;
	}

	if (toDetails != EMPTY && GET_PIECE_COLOR(fromDetails) == GET_PIECE_COLOR(toDetails)) {
		return FLAG_INVALID;
	}

	if ((getValidMoves(from) & (1ULL << (to - 1))) == 0) {
		return FLAG_INVALID;
	}

	uint16_t flag = FLAG_QUIET;
	bool isCapture = (toDetails != EMPTY);
	uint8_t pieceType = GET_PIECE_TYPE(fromDetails);

	if (pieceType == PAWN) {
		int fromRow = (from - 1) / 8;
		int toRow = (to - 1) / 8;
		int fromCol = (from - 1) % 8;
		int toCol = (to - 1) % 8;

		if (std::abs(toRow - fromRow) == 2) {
			flag = FLAG_DOUBLE_PAWN_PUSH;
		} else if (toCol != fromCol && toDetails == EMPTY) {
			flag = FLAG_EN_PASSANT;
		} else if (toRow == 0 || toRow == 7) {
			flag = isCapture ? FLAG_PROMPT_CAPT_QUEEN : FLAG_PROMOTION_QUEEN;
		} else if (isCapture) {
			flag = FLAG_CAPTURE;
		}
	} else if (pieceType == KING) {
		int diff = to - from;
		if (diff == 2) flag = FLAG_KING_CASTLE;
		else if (diff == -2) flag = FLAG_QUEEN_CASTLE;
		else if (isCapture) flag = FLAG_CAPTURE;
	} else {
		if (isCapture) flag = FLAG_CAPTURE;
	}

	// Returns packed layout: [4-bit flag] [6-bit from square] [6-bit to square]
	return flag | (((from - 1) & 0x3F) << 6) | ((to - 1) & 0x3F);
}

void ChessEngine::setPiece(int square, uint8_t piece_details) {
	// Explanation:
	// 	uint64 has 16x4-bits
	// 		i.e you can store 16 piece data in 1 uint64
	// 	Hence, using 4 uint64 gives us
	// 	0xF is 0b1111 so offsetting 0xF by bit offset created something like: 0000...1111....0000
	// 	~(0xF << bitOffset) then converts that to 1111...0000....1111
	// 	boardData[arrayIdx] &= ... then sets all other bits as same but the particular 0 bits clear that nibble
	int idx = square - 1;
	int arrayIdx = idx / 16;
	int bitOffset = (idx % 16) * 4; // Which nibble

	boardData[arrayIdx] &= ~(0xFULL << bitOffset); // Clear the particular Bit
	boardData[arrayIdx] |= ((uint64_t)(piece_details & 0xFULL) << bitOffset); // Set
}

bool ChessEngine::SetFEN(const std::string &FEN) {
	// Returns true if valid FEN else false
	//
	// Starting Position (Classical):
	// rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1
	// |-----------------------------------------------| | | | | |
	//                 pieces                           side castle ep hm fm
	//
	// String Stores:
	// 1. Piece placement all, each / separated is an rank
	// 2. Whose turn to play ('w' or 'b')
	// 3. Castling rights ("KQkq", any subset, or "-" if none)
	// 4. En passant target square (e.g. "e3") or "-" if none
	// 5. Halfmove clock (for the 50-move rule)
	// 6. Fullmove number (starts at 1 and increments after Black moves)

	memset(boardData, 0, sizeof(boardData));
	whiteCanCastleKingSide = false;
	whiteCanCastleQueenSide = false;
	blackCanCastleKingSide = false;
	blackCanCastleQueenSide = false;

	enPasantSquare = 0;

	halfMoveCount = 0;
	fullMoveCount = 1;

	std::stringstream ss(FEN);
	std::string placement, castling, ep;
	char active;

	// 5 and 6.
	if (!(ss >> placement >> active >> castling >> ep >> halfMoveCount >> fullMoveCount)) {
		return false;
	}

	// 1.
	int rank = 8;
	int file = 1;
	for (auto c: placement) {
		if (c == '/') {
			if (file != 9) return false;

			rank--;
			file = 1;
			continue;
		}

		if (c >= '1' && c <= '8') {
			file += c - '0';
			if (file > 9) return false;
			continue;
		}

		uint8_t piece = EMPTY;
		switch (c) {
			case 'P': piece = PAWN | WHITE; break;
			case 'p': piece = PAWN | BLACK; break;

			case 'N': piece = KNIGHT | WHITE; break;
			case 'n': piece = KNIGHT | BLACK; break;

			case 'B': piece = BISHOP | WHITE; break;
			case 'b': piece = BISHOP | BLACK; break;

			case 'R': piece = ROOK | WHITE; break;
			case 'r': piece = ROOK | BLACK; break;

			case 'Q': piece = QUEEN | WHITE;  break;
			case 'q': piece = QUEEN | BLACK;  break;

			case 'K': piece = KING | WHITE;   break;
			case 'k': piece = KING | BLACK;   break;

			default: return false;
		}

		int square = (rank - 1) * 8 + file;
		setPiece(square, piece);
		file++;
	}

	// 2.
	if (active == 'w' || active == 'W') {
		whites_turn_to_move = true;
	} else if (active == 'b' || active == 'B') {
		whites_turn_to_move = false;
	} else {
		return false;
	}

	// 3.
	if (castling != "-") {
		for (auto c: castling) {
			switch (c) {
				case 'K': whiteCanCastleKingSide = true; break;
				case 'Q': whiteCanCastleQueenSide = true; break;
				case 'k': blackCanCastleKingSide = true; break;
				case 'q': blackCanCastleQueenSide = true; break;
				default: return false;
			}
		}
	}

	// 4.
	if (ep != "-") {
		if (ep.size() != 2) {
			return false;
		}

		char fileChar = ep[0];
		char rankChar = ep[1];

		if (fileChar < 'a' || fileChar > 'h')
			return false;

		if (rankChar < '1' || rankChar > '8')
			return false;

		int file = fileChar - 'a';
		int rank = rankChar - '1';

		enPasantSquare = (rank * 8 + file) + 1;
	}

	return true;
}

void ChessEngine::SquareToAlphabet(uint8_t square, char data[3]) {
	// Converts 1-64 index to "a1"-"h8"
	if (square < 1 || square > 64) {
		data[0] = '\0';
		data[1] = '\0';
		return;
	}

	int file = (square - 1) % 8; // 0-7
	int rank = (square - 1) / 8; // 0-7

	data[0] = 'a' + file;
	data[1] = '1' + rank;
	data[2] = '\0';
}

bool ChessEngine::hasInsufficientMaterial(void) {
	int whiteBishopCount = 0;
	int whiteKnightCount = 0;
	int blackBishopCount = 0;
	int blackKnightCount = 0;
	int lightSquareBishops = 0;
	int darkSquareBishops = 0;
	bool hasKnight = false;

	for (uint8_t i = 1; i <= 64; i++) {
		uint8_t pieceDetails = PieceDetails(i);
		switch (GET_PIECE_TYPE(pieceDetails)) {
			// If there are any pawns, rooks, or queens, checkmate is always possible
			case PAWN: return false;
			case ROOK: return false;
			case QUEEN: return false;
			case BISHOP: {
				if (GET_PIECE_COLOR(pieceDetails) == WHITE) {
					whiteBishopCount++;
				} else {
					blackBishopCount++;
				}

				uint8_t sq = i - 1;
				uint8_t row = sq / 8;
				uint8_t col = sq % 8;
				if ((row + col) % 2 == 0) {
					darkSquareBishops++;
				} else {
					lightSquareBishops++;
				}
				break;
			}
			case KNIGHT: {
				hasKnight = true;
				if (GET_PIECE_COLOR(pieceDetails) == WHITE) {
					whiteKnightCount++;
				} else {
					blackKnightCount++;
				}
				break;
			}
			default: break;
		}
	}

	int whiteMinors = whiteBishopCount + whiteKnightCount;
	int blackMinors = blackBishopCount + blackKnightCount;
	int totalMinors = whiteMinors + blackMinors;
	int totalBishops = whiteBishopCount + blackBishopCount;

	// 1. King vs King
	if (totalMinors == 0) {
		return true;
	}
	// 2.	King + Bishop vs King
	// 	OR King + Knight vs King (1 minor piece total)
	if (totalMinors == 1) {
		return true;
	}

	// 3. Only bishops remain (no knights), and every bishop on the board
	//    sits on the same colored square (e.g. K+B vs K+B, same-color bishops,
	//    or even K+B+B vs K+B if all same color) — mate can never be forced
	if (!hasKnight && totalBishops == totalMinors && (lightSquareBishops == 0 || darkSquareBishops == 0)) {
		return true;
	}

	// 4. King + Knight vs King + Knight
	if (totalMinors == 2 && whiteKnightCount == 1 && blackKnightCount == 1) {
		return true;
	}

	return false;
}