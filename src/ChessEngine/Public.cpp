#include "ChessEngine.hpp"

#include <string>
#include <sstream>

void ChessEngine::SetBoard(const std::string FEN) {
	SetFEN(FEN);
	return;
}

uint8_t ChessEngine::PieceDetails(uint8_t square) {
	// Use: Just make use of the MACROS
	// 	> Note that value range is [1, 64]
	// 	details = PieceDetails(64);
	// 	type = details & 0b0111;
	// 	color = details & 0b1000;
	// 	if (type == ROOK) ...
	uint8_t idx = square - 1;
	uint8_t arrayIdx = idx / 16;
	uint8_t bitOffset = (idx % 16) * 4;

	return ((boardData[arrayIdx] >> bitOffset) & 0xFULL);
}

bool ChessEngine::MovePiece(int from, int to, uint8_t promotionType) {
	// If viewing previous moves, don't allow moves:
	// if (this->historyIndex != this->moveHistory.size() - 1) {
	// 	return false;
	// }

	uint16_t packedMove = moveDetails(from, to);
	if (packedMove == FLAG_INVALID) {
		return false;
	}

	uint16_t flag = packedMove & 0xF000;
	uint8_t pieceDetails = PieceDetails(from);

	// Halfmove clock
	bool isPawnMove = GET_PIECE_TYPE(pieceDetails) == PAWN;
	bool isCapture =
		flag == FLAG_CAPTURE ||
		flag == FLAG_EN_PASSANT ||
		flag == FLAG_PROMPT_CAPT_KNIGHT ||
		flag == FLAG_PROMPT_CAPT_BISHOP ||
		flag == FLAG_PROMPT_CAPT_ROOK ||
		flag == FLAG_PROMPT_CAPT_QUEEN;

	if (isPawnMove || isCapture) {
		halfMoveCount = 0;
	} else {
		halfMoveCount++;
	}

	int nextEnPassant = 0;

	// Handle special cases first:
	if (flag == FLAG_EN_PASSANT) {
		int epIdx = ((from - 1) / 8) * 8 + ((to - 1) % 8);
		setPiece(epIdx + 1, EMPTY);
	} else if (flag == FLAG_DOUBLE_PAWN_PUSH) {
		nextEnPassant = (from + to) / 2;
	} else if (flag == FLAG_KING_CASTLE) {
		setPiece(to - 1, PieceDetails(to + 1));
		setPiece(to + 1, EMPTY);
	} else if (flag == FLAG_QUEEN_CASTLE) {
		setPiece(to + 1, PieceDetails(to - 2));
		setPiece(to - 2, EMPTY);
	}

	// Handle promotion
	if (flag >= FLAG_PROMOTION_KNIGHT) {
		uint8_t color = GET_PIECE_COLOR(pieceDetails);
		// Apply the selected promotion type:
		pieceDetails = promotionType | color;
	}

	// Update castling rights if Kings or Rooks move, or if a Rook is captured
	if (from == 5) { // White King
		whiteCanCastleKingSide = false;
		whiteCanCastleQueenSide = false;
	} else if (from == 61) { // Black King
		blackCanCastleKingSide = false;
		blackCanCastleQueenSide = false;
	}

	// Update rights if a rook moves from its starting position or is captured on its starting position
	if (from == 1 || to == 1) whiteCanCastleQueenSide = false;
	if (from == 8 || to == 8) whiteCanCastleKingSide = false;
	if (from == 57 || to == 57) blackCanCastleQueenSide = false;
	if (from == 64 || to == 64) blackCanCastleKingSide = false;

	// Move the fucking pieces finally
	setPiece(to, pieceDetails);
	setPiece(from, EMPTY);

	// Save the en passant state (resets to 0 if no double pawn push occurred)
	enPasantSquare = nextEnPassant;

	// Update fullmove counter (after Black moves)
	if (!whites_turn_to_move) {
		fullMoveCount++;
	}

	// Switch side to move
	whites_turn_to_move = !whites_turn_to_move;

	return true;
}

bool ChessEngine::isInCheck(uint8_t color) {
	int kingSquare = 0;
	for (int i = 1; i <= 64; i++) {
		uint8_t p = PieceDetails(i);
		if (GET_PIECE_TYPE(p) == KING && GET_PIECE_COLOR(p) == color) {
			kingSquare = i;
			break;
		}
	}

	if (kingSquare == 0) {
		return false;
	}

	uint8_t enemyColor = (color == WHITE) ? BLACK : WHITE;
	return isKingAttached(kingSquare, enemyColor);
}

bool ChessEngine::isCheckmate(uint8_t color) {
	return isInCheck(color) && !hasLegalMoves(color);
}

bool ChessEngine::isDraw(void) {
	// 50 move rule:
	if (fullMoveCount >= 50) {
		return true;
	}

	// TODO: Threefold repetitions

	// Insufficient material
	if (hasInsufficientMaterial()) {
		return true;
	}

	// Stalement:
	return (!isInCheck(WHITE) && !hasLegalMoves(WHITE)) || (!isInCheck(BLACK) && !hasLegalMoves(BLACK));
}

bool ChessEngine::IsPromotionMove(int from, int to) {
	if (from < 1 || from > 64 || to < 1 || to > 64) return false;
	uint16_t packed = moveDetails(from, to);
	if (packed == FLAG_INVALID) return false;
	uint16_t flag = packed & 0xF000;
	return flag >= FLAG_PROMOTION_KNIGHT; // Covers plain promotions and capture-promotions alike
}

uint64_t ChessEngine::getValidMoves(uint8_t square) {
	uint64_t validMoves;

	// Calculate valid moves:
	uint8_t pieceDetails = PieceDetails(square);
	uint8_t pieceType = GET_PIECE_TYPE(pieceDetails), pieceColor = GET_PIECE_COLOR(pieceDetails);

	switch (pieceType) {
		case PAWN: {
			validMoves = generatePawnMoves(square);
			break;
		}

		case ROOK: {
			validMoves = generateRookMoves(square);
			break;
		}

		case KNIGHT: {
			validMoves = generateKnightMoves(square);
			break;
		}

		case BISHOP: {
			validMoves = generateBishopMoves(square);
			break;
		}

		case QUEEN: {
			validMoves = generateQueenMoves(square);
			break;
		}

		case KING: {
			validMoves = generateKingMoves(square);
			break;
		}

		case EMPTY:
		default: {
			validMoves = 0;
			break;
		}
	}

	// Validate if the move is possible or not i.e
	// - will moving the piece cause check
	// - will moving the piece block check
	// Basically look into future XD

	// Filter legal moves by simulating them
	// Why simulate:
	// 	Cause I can't find any other solution
	// 	The problem: can't find if doing said move will not result in check
	// 	and cause 64 only square, the total worst case calculation should be pretty small (I hope XD)
	// TODO: find faster, better solution, maybe parallelism but that is not the best I think
	uint64_t legalMoves = 0;
	for (int toIdx = 0; toIdx < 64; ++toIdx) {
		if ((validMoves & (1ULL << toIdx)) == 0) continue;

		uint8_t toSquare = toIdx + 1;
		uint8_t originalToPiece = PieceDetails(toSquare);

		// Track state for en passant simulations
		uint8_t epPawnSquare = 0;
		uint8_t originalEpPiece = EMPTY;
		if (pieceType == PAWN && toSquare == enPasantSquare) {
			int fromCol = (square - 1) % 8;
			int toCol = toIdx % 8;
			if (fromCol != toCol && originalToPiece == EMPTY) {
				epPawnSquare = ((square - 1) / 8) * 8 + toCol + 1;
				originalEpPiece = PieceDetails(epPawnSquare);
				setPiece(epPawnSquare, EMPTY);
			}
		}

		// Execute pseudo-move
		setPiece(toSquare, pieceDetails);
		setPiece(square, EMPTY);

		// Check if our king is safe after this move
		if (!isInCheck(pieceColor)) {
			legalMoves |= (1ULL << toIdx);
		}

		// Revert board state back to normal
		setPiece(square, pieceDetails);
		setPiece(toSquare, originalToPiece);
		if (epPawnSquare != 0) {
			setPiece(epPawnSquare, originalEpPiece);
		}
	}
	return legalMoves;
}

std::string ChessEngine::GetFEN(void) {
	std::stringstream fen;

	// 1.
	for (int rank = 8; rank >= 1; rank--) {
		int empty = 0;

		for (int file = 1; file <= 8; file++) {
			int square = (rank - 1) * 8 + file;
			uint8_t piece = PieceDetails(square);

			if (piece == EMPTY) {
				empty++;
				continue;
			}

			if (empty) {
				fen << empty;
				empty = 0;
			}

			bool white = (piece & WHITE);
			switch (piece & 0b0111) {
				case PAWN:   fen << (white ? 'P' : 'p'); break;
				case KNIGHT: fen << (white ? 'N' : 'n'); break;
				case BISHOP: fen << (white ? 'B' : 'b'); break;
				case ROOK:   fen << (white ? 'R' : 'r'); break;
				case QUEEN:  fen << (white ? 'Q' : 'q'); break;
				case KING:   fen << (white ? 'K' : 'k'); break;
				default: return "";
			}
		}

		if (empty) fen << empty;

		if (rank != 1) fen << '/';
	}

	// 2.
	fen << ' ';
	fen << (whites_turn_to_move ? 'w' : 'b');


	// 3.
	fen << ' ';
	bool anyCastle = false;
	if (whiteCanCastleKingSide) {
		fen << 'K';
		anyCastle = true;
	}
	if (whiteCanCastleQueenSide) {
		fen << 'Q';
		anyCastle = true;
	}

	if (blackCanCastleKingSide) {
		fen << 'k';
		anyCastle = true;
	}

	if (blackCanCastleQueenSide) {
		fen << 'q';
		anyCastle = true;
	}
	if (!anyCastle) fen << '-';


	// 4.
	fen << ' ';
	if (enPasantSquare == 0) {
		fen << '-';
	} else {
		char square[3];
		SquareToAlphabet(enPasantSquare, square);
		fen << square;
	}


	// 5, 6.
	fen << ' ';
	fen << halfMoveCount;
	fen << ' ';
	fen << fullMoveCount;

	return fen.str();
}

void ChessEngine::AddMoveToHistory(void) {
	std::string FEN = GetFEN();

	// If we stepped back and made a new move, clear the undone "future" history
	if (this->historyIndex + 1 < this->moveHistory.size()) {
		this->moveHistory.erase(this->moveHistory.begin() + this->historyIndex + 1, this->moveHistory.end());
	}

	this->moveHistory.push_back(FEN);
	this->historyIndex = this->moveHistory.size() - 1;
}