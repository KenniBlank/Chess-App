#ifndef ChessEngine_H
#define ChessEngine_H

#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>

#define GET_PIECE_TYPE(pieceDetails) (pieceDetails & 0b0111)
#define GET_PIECE_COLOR(pieceDetails) (pieceDetails & 0b1000)

class ChessEditorAccessor;

class ChessEngine {
	private:
		uint64_t boardData[4];			// 1 nibble for each square

		bool whiteCanCastleKingSide;
		bool whiteCanCastleQueenSide;
		bool blackCanCastleKingSide;
		bool blackCanCastleQueenSide;

		int enPasantSquare;			// if e2 to e4, this will be e3 set i.e the square that was jumped over

		int fullMoveCount;
		int halfMoveCount;

		enum MoveFlags : uint16_t {
			FLAG_QUIET		= 0x0000,
			FLAG_DOUBLE_PAWN_PUSH	= 0x1000,
			FLAG_KING_CASTLE	= 0x2000,
			FLAG_QUEEN_CASTLE	= 0x3000,

			FLAG_CAPTURE		= 0x4000,
			FLAG_EN_PASSANT		= 0x5000,

			FLAG_PROMOTION_KNIGHT	= 0x8000,
			FLAG_PROMOTION_BISHOP	= 0x9000,
			FLAG_PROMOTION_ROOK	= 0xA000,
			FLAG_PROMOTION_QUEEN	= 0xB000,

			FLAG_PROMPT_CAPT_KNIGHT	= 0xC000,
			FLAG_PROMPT_CAPT_BISHOP	= 0xD000,
			FLAG_PROMPT_CAPT_ROOK	= 0xE000,
			FLAG_PROMPT_CAPT_QUEEN	= 0xF000,

			FLAG_INVALID		= 0xFFFF
		};
		void setPiece(int square, uint8_t piece_details);
		uint16_t moveDetails(int from, int to);

		uint64_t generatePawnMoves(uint8_t square);
		uint64_t generateRookMoves(uint8_t square);
		uint64_t generateKnightMoves(uint8_t square);
		uint64_t generateBishopMoves(uint8_t square);
		uint64_t generateQueenMoves(uint8_t square);
		uint64_t generateKingMoves(uint8_t square);

		bool isKingAttached(int square, uint8_t enemyColor);
		bool hasLegalMoves(uint8_t color);
		bool hasInsufficientMaterial(void);

		void SquareToAlphabet(uint8_t square, char data[3]);
		bool SetFEN(const std::string &FEN);

	public:
		// Ideally, I wouldn't want these public:
		std::vector<std::string> moveHistory;

		bool whites_turn_to_move;
		size_t historyIndex = 0;

		enum: uint8_t {
			// 4 bits used:
			// 	abcd
			// 	a: COLOR Bit
			// 	bcd: 7 PieceState + 1 extra bit (0b111) (TODO: make use of it)
			EMPTY = 0b0000,
			PAWN = 0b0001,
			KNIGHT = 0b0010,
			BISHOP = 0b0011,
			ROOK = 0b0100,
			QUEEN = 0b0101,
			KING = 0b0110,

			WHITE = 0b1000,
			BLACK = 0b0000,
		};

		// Ideally, I wouldn't want these public:
		uint8_t PieceDetails(uint8_t square);
		bool IsPromotionMove(int from, int to);

		void SetBoard(const std::string FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
		bool MovePiece(int from, int to, uint8_t promotionType = QUEEN);
		bool isInCheck(uint8_t color);
		bool isCheckmate(uint8_t color);
		bool isDraw(void);
		uint64_t getValidMoves(uint8_t square);

		std::string GetFEN(void);
		void AddMoveToHistory(void);

		// Grant access exclusively to this class
		friend class ChessEditorAccessor;
};

#endif