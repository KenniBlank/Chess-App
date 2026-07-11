// TODO:
// - [x] Board Setup
// - [x] Chess Piece Rendering
// - [x] Drag / Select Moves option
// - [x] Allow 1 move per play on each side, flip board depending on whose's turn
// - [x] On selecting piece, show and allow only valid moves
// 	- [x] Rook Moves
// 	- [x] Knight Moves
// 	- [x] Bishop Moves
// 	- [x] Queen Moves: Rook + Bishop
// 	- [x] King Moves, castles + block all other piece's move if it results in check ...
// 	- [x] Pawn Moves: en pasant
// 	- [x] Validate Moves: Block moves that result in check, validate move to only allow moves that doesn't result in check...
// - [x] Render Valid Moves in UI
// - [x] Pawn Promotion options
// - [x] Halfmove/ Fullmove i.e 50 move rule: If no capture/ pawn advance in that many moves (50 each), draw
// - [ ] Game History and Export/Import
// 	- [x] FEN
// 	- [ ] PGN
// 	- [ ] Game Stack so that prev moves can be visualized
// 	- [ ] Import/Export the game
// - [ ] UI touch up: animations
// - [ ] Archive it, May upgrade to use minMax AI for 1P game or even stockfish

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <SDL3_image/SDL_image.h>

#include <cmath>
#include <cstdint>

#include <filesystem>
#include <string>

#define CLAY_IMPLEMENTATION
#include "clay.h"
#include "clay_renderer_SDL3.c"

#define METADATA_TYPE_STRING "APP/GAME"
#define METADATA_NAME "Simple 2P Chess"
#define METADATA_IDENTIFIER "com.PLACEHOLDER"
#define METADATA_VERSION "0.1.0"
#define TITLE "PLACEHOLDER"
#define UNPACK_COLOR(rgba) rgba.r, rgba.g, rgba.b, rgba.a
#define FPS 24.0f

enum {
	FONT_ID_24_PX,
	TOTAL_FONTS_LOADED
};

static const struct {
	const char *key;
	const char *value;
} metaDatas[] = {
	{ SDL_PROP_APP_METADATA_NAME_STRING, METADATA_NAME },
	{ SDL_PROP_APP_METADATA_VERSION_STRING, METADATA_VERSION },
	{ SDL_PROP_APP_METADATA_TYPE_STRING, METADATA_TYPE_STRING },

	{ SDL_PROP_APP_METADATA_COPYRIGHT_STRING, "Placed in the public domain" },
	{ SDL_PROP_APP_METADATA_URL_STRING, "https://birajtiwari.com.np" },
	{ SDL_PROP_APP_METADATA_CREATOR_STRING, "Biraj Tiwari" },
};

inline const std::filesystem::path& Assets() {
	// Use exmaple:
	// 	auto font = Assets() / "fonts" / "Roboto-Regular.ttf";
	// 	auto icon = Assets() / "icons" / "appIcon.png";
	static const std::filesystem::path path = std::filesystem::path(SDL_GetBasePath()) / "resources";
	return path;
}

inline const std::filesystem::path& SavesDir() {
	// The function returns path to where game data can be saved
	//
	// GEMINI Created this function(Pseudo Created, I rewrote it to be better), didn't know SDL had this kind of helper i.e SDL_GetPrefPath
	// 	This makes my life easier: don't need to worry about where to save app data
	static const std::filesystem::path path = [] {
		std::filesystem::path p;
		char* pref = SDL_GetPrefPath(METADATA_IDENTIFIER, METADATA_NAME);
		if (pref) {
			p = std::filesystem::path(pref) / "games";
			SDL_free(pref);
		} else {
			p = std::filesystem::path("games");
		}

		std::error_code ec;
		std::filesystem::create_directories(p, ec);

		if (ec) {
			SDL_Log("Error: %s\n", ec.message().c_str());
		}
		return p;
	}();

	return path;
}

#define BOARD_SIZE_PERCENT 0.85f // Window W/H * this
#define BOARD_OUTER_PADDING(windowH, windowW) static_cast<uint8_t>(fmin(windowH, windowW) * 0.01f)
#define PIECE_SIZE_PERCENT 0.85f // This is in regards to how big the square containing the piece is

#define PROMO_CELL_SIZE(windowW, windowH) static_cast<float>(fmin(windowH, windowW) * BOARD_SIZE_PERCENT / 8.0f)
#define PROMO_CELL_GAP(windowW, windowH) (BOARD_OUTER_PADDING(windowH, windowW) * 2)
#define PROMO_PANEL_PADDING(windowW, windowH) BOARD_OUTER_PADDING(windowH, windowW)
#define PROMO_CHOICE_COUNT 4

namespace App {
	#define GET_PIECE_TYPE(pieceDetails) (pieceDetails & 0b0111)
	#define GET_PIECE_COLOR(pieceDetails) (pieceDetails & 0b1000)

	class ChessEngine {
		private:
		uint64_t boardData[4]; // 1 nibble for each square

		bool whiteCanCastleKingSide;
		bool whiteCanCastleQueenSide;
		bool blackCanCastleKingSide;
		bool blackCanCastleQueenSide;

		int enPasantSquare; // if e2 to e4, this will be e3 set i.e the square that was jumped over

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

		uint64_t generatePawnMoves(uint8_t square) {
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

		uint64_t generateRookMoves(uint8_t square) {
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

		uint64_t generateKnightMoves(uint8_t square) {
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

		uint64_t generateBishopMoves(uint8_t square) {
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

		uint64_t generateQueenMoves(uint8_t square) {
			return generateBishopMoves(square) | generateRookMoves(square);
		}

		uint64_t generateKingMoves(uint8_t square) {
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

		bool isKingAttached(int square, uint8_t enemyColor) {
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

		bool hasLegalMoves(uint8_t color) {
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

		inline uint16_t moveDetails(int from, int to) {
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

		inline void setPiece(int square, uint8_t piece_details) {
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

		inline bool SetFEN(const std::string &FEN) {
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

			SDL_memset(boardData, 0, sizeof(boardData));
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

		void SquareToAlphabet(uint8_t square, char data[3]) {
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

		bool hasInsufficientMaterial() {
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
		public:

		bool whites_turn_to_move;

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

		inline void SetBoard(const std::string FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1") {
			SetFEN(FEN);
			return;
		}

		uint8_t PieceDetails(uint8_t square) {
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

		bool MovePiece(int from, int to, uint8_t promotionType = QUEEN) {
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

		inline bool isInCheck(uint8_t color) {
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

		inline bool isCheckmate(uint8_t color) {
			return isInCheck(color) && !hasLegalMoves(color);
		}

		inline bool isDraw() {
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

		inline bool IsPromotionMove(int from, int to) {
			if (from < 1 || from > 64 || to < 1 || to > 64) return false;
			uint16_t packed = moveDetails(from, to);
			if (packed == FLAG_INVALID) return false;
			uint16_t flag = packed & 0xF000;
			return flag >= FLAG_PROMOTION_KNIGHT; // Covers plain promotions and capture-promotions alike
		}

		uint64_t getValidMoves(uint8_t square) {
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

		std::string GetFEN(void) {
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
	};

	struct AppState {
		void* clayArenaMemory;

		Clay_SDL3RendererData rendererData;
		SDL_Window *window;

		struct Options {
			int windowWidth = 800;
			int windowHeight = 800;
			bool flipBoardOnMoveSwitch = false;

			#ifndef FPS
			bool vsync = true;
			#else
			bool vsync = false;
			#endif
		} Options;

		float mouseX = -1.0f;
		float mouseY = -1.0f;
		bool mouseLeftDown = false;

		ChessEngine chessBoard;

		// For moving pieces:
		int selectedSquare = 0;
		bool isDragging = false;

		// When a pawn move reaches the back rank, we pause here and show a piece picker instead of committing the move immediately
		// Both non-zero means "awaiting a promotion choice"
		int promotionFromSquare = 0;
		int promotionToSquare = 0;

		SDL_Texture* pieceTextures[16]; // Texture cache for pieces
	};

	inline int GetSquareFromMouse(float x, float y, float windowW, float windowH, bool isWhitePerspective = true) {
		float boardSize = fmin(windowH, windowW) * BOARD_SIZE_PERCENT;
		uint16_t padding = BOARD_OUTER_PADDING(windowH, windowW);

		// Calculate the physical start coordinates of the board container
		float boardStartX = (windowW - boardSize) / 2.0f;
		float boardStartY = (windowH - boardSize) / 2.0f;

		// Check if the mouse is outside the inner padded bounds
		if (
			x < boardStartX + padding || x >= boardStartX + boardSize - padding ||
			y < boardStartY + padding || y >= boardStartY + boardSize - padding
		) {
			return 0;
		}

		float squareSize = (boardSize - (padding * 2.0f)) / 8.0f;
		int col = (x - boardStartX - padding) / squareSize;
		int row = (y - boardStartY - padding) / squareSize;

		if (!isWhitePerspective) {
			col = 7 - col;
			row = 7 - row;
		}

		// Translate the grid coordinate (0-7) back to the 1-64 index notation
		return (7 - row) * 8 + col + 1;
	}

	inline int GetPromotionChoiceFromMouse(float x, float y, float windowW, float windowH) {
		// Returns which promotion choice (0=Queen, 1=Rook, 2=Bishop, 3=Knight) the mouse is over, or
		// -1 if the click didn't land on any choice cell
		float panelWidth = PROMO_CHOICE_COUNT * PROMO_CELL_SIZE(windowW, windowH) + (PROMO_CHOICE_COUNT - 1) * PROMO_CELL_GAP(windowW, windowH) + PROMO_PANEL_PADDING(windowW, windowH) * 2.0f;
		float panelHeight = PROMO_CELL_SIZE(windowW, windowH) + PROMO_PANEL_PADDING(windowW, windowH) * 2.0f;

		float panelX = (windowW - panelWidth) / 2.0f;
		float panelY = (windowH - panelHeight) / 2.0f;

		for (int i = 0; i < PROMO_CHOICE_COUNT; ++i) {
			float cellX = panelX + PROMO_PANEL_PADDING(windowW, windowH) + i * (PROMO_CELL_SIZE(windowW, windowH) + PROMO_CELL_GAP(windowW, windowH));
			float cellY = panelY + PROMO_PANEL_PADDING(windowW, windowH);

			if (x >= cellX && x < cellX + PROMO_CELL_SIZE(windowW, windowH) && y >= cellY && y < cellY + PROMO_CELL_SIZE(windowW, windowH)) {
				return i;
			}
		}
		return -1;
	}

	inline void LoadChessPieces(AppState* appState, std::string location = "cburnett") {
		// THIS FUNCTION WAS CREATED WITH THE HELP OF AI
		// I just didn't know how so this is something I copy pasted from gemini. If any errors occur in this code and I can't debug, it's from here

		// 1. Get the primary display ID
		SDL_DisplayID displayID = SDL_GetPrimaryDisplay();

		// Default fallback size if display query fails
		int screenWidth = 800;
		int screenHeight = 800;

		// 2. Fetch the desktop display mode to get the maximum screen resolution
		const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(displayID);
		if (mode) {
			screenWidth = mode->w;
			screenHeight = mode->h;
		} else {
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to get desktop display mode: %s", SDL_GetError());
		}

		// 3. Calculate target piece size based on the window constraints and board layout percentages
		// Your layout tracks: boardSize = fmin(windowH, windowW) * BOARD_SIZE_PERCENT
		float maxPossibleBoardSize = fmin(screenWidth, screenHeight) * BOARD_SIZE_PERCENT;
		float maxSquareSize = (maxPossibleBoardSize - (BOARD_OUTER_PADDING(screenWidth, screenHeight) * 2.0f)) / 8.0f;

		int targetWidth = static_cast<int>(maxSquareSize * PIECE_SIZE_PERCENT);
		int targetHeight = targetWidth;

		// Safety fallback to ensure dimensions are valid
		if (targetWidth <= 0) {
			targetWidth = 64;
			targetHeight = 64;
		}

		// Lambda Function:
		auto loadPiece = [&](uint8_t type, const char* filename) {
			std::string fullPath = (Assets() / location / filename).string();

			SDL_IOStream* stream = SDL_IOFromFile(fullPath.c_str(), "rb");
			if (!stream) {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to open file %s: %s", fullPath.c_str(), SDL_GetError());
				return;
			}

			// Rasterize the SVG at the exact resolution matching the highest potential screen space
			SDL_Surface* surface = IMG_LoadSizedSVG_IO(stream, targetWidth, targetHeight);
			SDL_CloseIO(stream);

			if (!surface) {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to rasterize SVG %s: %s", fullPath.c_str(), SDL_GetError());
				return;
			}

			appState->pieceTextures[type] = SDL_CreateTextureFromSurface(appState->rendererData.renderer, surface);
			SDL_DestroySurface(surface);

			if (!appState->pieceTextures[type]) {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to create texture for %s: %s", fullPath.c_str(), SDL_GetError());
			}
		};

		// Load White Pieces
		loadPiece(ChessEngine::WHITE | ChessEngine::PAWN, "wP.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::KNIGHT, "wN.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::BISHOP, "wB.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::ROOK, "wR.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::QUEEN, "wQ.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::KING, "wK.svg");

		// Load Black Pieces
		loadPiece(ChessEngine::BLACK | ChessEngine::PAWN, "bP.svg");
		loadPiece(ChessEngine::BLACK | ChessEngine::KNIGHT, "bN.svg");
		loadPiece(ChessEngine::BLACK | ChessEngine::BISHOP, "bB.svg");
		loadPiece(ChessEngine::BLACK | ChessEngine::ROOK, "bR.svg");
		loadPiece(ChessEngine::BLACK | ChessEngine::QUEEN, "bQ.svg");
		loadPiece(ChessEngine::BLACK | ChessEngine::KING, "bK.svg");
	}

	inline void CompletePromotion(App::AppState *appState, uint8_t chosenPieceType) {
		// Called once the user picks a piece from the promotion overlay;
		if (appState->chessBoard.MovePiece(appState->promotionFromSquare, appState->promotionToSquare, chosenPieceType)) {
			uint8_t nextPlayerColor = appState->chessBoard.whites_turn_to_move ? App::ChessEngine::WHITE : App::ChessEngine::BLACK;

			if (appState->chessBoard.isCheckmate(nextPlayerColor)) {
				SDL_Log("Game Over: Checkmate!");
			} else if (appState->chessBoard.isDraw()) {
				SDL_Log("Game Over: Draw!");
			}
		}

		// Clear promotion state
		appState->promotionFromSquare = 0;
		appState->promotionToSquare = 0;
		appState->selectedSquare = 0;
	}

	inline void CancelPendingPromotion(App::AppState *appState) {
		// Clear promotion state
		appState->promotionFromSquare = 0;
		appState->promotionToSquare = 0;
		appState->selectedSquare = 0;
	}

	inline void MovePieces(App::AppState *appState, int sq) {
		int from = appState->selectedSquare;

		if (appState->chessBoard.IsPromotionMove(from, sq)) {
			appState->promotionFromSquare = from;
			appState->promotionToSquare = sq;
			appState->selectedSquare = 0;
			return;
		}

		if (appState->chessBoard.MovePiece(from, sq)) {
			// TODO: Move is valid so save to a global data set describing state of the game
			// Evaluate game over conditions for the player whose turn it now is
			uint8_t nextPlayerColor = appState->chessBoard.whites_turn_to_move ? App::ChessEngine::WHITE : App::ChessEngine::BLACK;

			if (appState->chessBoard.isCheckmate(nextPlayerColor)) {
				// TODO: Update game state to freeze board / show victory UI
				SDL_Log("Game Over: Checkmate!");
			} else if (appState->chessBoard.isDraw()) {
				// TODO: Update game state to freeze board / show draw UI
				SDL_Log("Game Over: Draw!");
			}
		}
		appState->selectedSquare = 0;
	}
}

namespace Clay {
	static bool g_reinit_clay;
	static inline Clay_Dimensions SDL_MeasureText(Clay_StringSlice text, Clay_TextElementConfig *config, void *userData) {
		TTF_Font **fonts = static_cast<TTF_Font**>(userData);
		TTF_Font *font = fonts[config->fontId];
		int width, height;
		TTF_SetFontSize(font, config->fontSize);
		if (!TTF_GetStringSize(font, text.chars, text.length, &width, &height)) {
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to measure text: %s", SDL_GetError());
		}
		return Clay_Dimensions{ (float)width, (float)height };
	}

	void __ChessBoard_And_Piece__(App::AppState &appState) {
		constexpr Clay_Color COLOR_CHESS_BOARD_BG = {100, 100, 100, 255};
		constexpr Clay_Color COLOR_BLACK = {181, 136, 99, 255};
		constexpr Clay_Color COLOR_WHITE = {240, 217, 181, 255};
		constexpr Clay_Color COLOR_WHITE_SQUARE = COLOR_WHITE;
		constexpr Clay_Color COLOR_DARK_SQUARE = COLOR_BLACK;
		constexpr Clay_Color COLOR_VALID_CAPTURE = {255, 179, 83, 255};
		constexpr Clay_Color COLOR_VALID_DOT = {255, 255, 255, 255};
		constexpr Clay_Color COLOR_IN_CHECK = {200, 50, 50, 255};

		float boardSize = fmin(appState.Options.windowHeight, appState.Options.windowWidth) * BOARD_SIZE_PERCENT;
		float squareSize = (boardSize - (BOARD_OUTER_PADDING(appState.Options.windowHeight, appState.Options.windowWidth) * 2.0f)) / 8.0f;

		uint64_t validMoves = 0;
		if (appState.selectedSquare >= 1 && appState.selectedSquare <= 64) {
			validMoves = appState.chessBoard.getValidMoves(appState.selectedSquare);
		}

		CLAY(CLAY_ID("Board"), {
			.layout = {
				.sizing = {
					.width = CLAY_SIZING_FIXED(boardSize),
					.height = CLAY_SIZING_FIXED(boardSize)
				},
				.padding = CLAY_PADDING_ALL(BOARD_OUTER_PADDING(appState.Options.windowHeight, appState.Options.windowWidth)),
				.layoutDirection = CLAY_TOP_TO_BOTTOM,
			},
			.backgroundColor = COLOR_CHESS_BOARD_BG
		}) {
			for (int row = 0; row < 8; ++row) {
				CLAY(CLAY_IDI("Row", row), {
					.layout = {
						.sizing = { .width = CLAY_SIZING_GROW(), .height = CLAY_SIZING_FIXED(squareSize) },
						.layoutDirection = CLAY_LEFT_TO_RIGHT
					}
				}) {
					for (int col = 0; col < 8; ++col) {
						bool isWhitePerspective = appState.chessBoard.whites_turn_to_move;
						// If black's turn, flip indices
						// If flipBoardOnMoveSwitch flag set true only
						int displayRow = (isWhitePerspective || !appState.Options.flipBoardOnMoveSwitch) ? row : (7 - row);
						int displayCol = (isWhitePerspective || !appState.Options.flipBoardOnMoveSwitch) ? col : (7 - col);

						bool isLight = (displayRow + displayCol) % 2 == 0;
						int squareIndex = (7 - displayRow) * 8 + displayCol + 1;

						uint8_t piece = appState.chessBoard.PieceDetails(squareIndex);
						bool isSelected = (squareIndex == appState.selectedSquare);
						bool isValidMove = (validMoves & (1ULL << (squareIndex - 1))) != 0;

						Clay_Color squareColor = isLight ? COLOR_WHITE_SQUARE : COLOR_DARK_SQUARE;

						if (GET_PIECE_TYPE(piece) != App::ChessEngine::EMPTY) {
							if (appState.chessBoard.isInCheck(GET_PIECE_COLOR(piece))) {
								if (appState.chessBoard.isCheckmate(GET_PIECE_COLOR(piece))) {
									squareColor = COLOR_IN_CHECK;
								} else if (GET_PIECE_TYPE(piece) == App::ChessEngine::KING) {
									squareColor = COLOR_IN_CHECK;
								}
							} else if (appState.chessBoard.isDraw()) {
								squareColor = COLOR_VALID_CAPTURE;
							} else if (isValidMove) {
								squareColor = COLOR_VALID_CAPTURE;
							} else  if (isSelected) {
								squareColor = { 255, 255, 100, 255 }; // Yellow highlight
							}
						}

						CLAY(CLAY_IDI("Column", squareIndex), {
							.layout = {
								.sizing = { .width = CLAY_SIZING_FIXED(squareSize), .height = CLAY_SIZING_FIXED(squareSize) },
								.childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
							},
							.backgroundColor = squareColor,
						}) {
							// Only render the piece if it exists AND is not actively being dragged
							if (piece != App::ChessEngine::EMPTY && !(isSelected && appState.isDragging)) {
								SDL_Texture* pieceTexture = appState.pieceTextures[piece];
								if (pieceTexture) {
									float pieceSize = squareSize * PIECE_SIZE_PERCENT;
									CLAY(CLAY_IDI("Piece", squareIndex), {
										.layout = {
											.sizing = {
												.width = CLAY_SIZING_FIXED(pieceSize),
												.height = CLAY_SIZING_FIXED(pieceSize)
											}
										},
										.image = { .imageData = pieceTexture }
									});
								}
							}

							// Render a subtle UI dot element for valid moves on empty squares
							if (isValidMove && piece == App::ChessEngine::EMPTY) {
								float dotSize = squareSize * 0.3f; // Make it a small centered circle
								CLAY(CLAY_IDI("MoveDot", squareIndex), {
									.layout = { .sizing = { .width = CLAY_SIZING_FIXED(dotSize), .height = CLAY_SIZING_FIXED(dotSize) } },
									.backgroundColor = COLOR_VALID_DOT,
									.cornerRadius = CLAY_CORNER_RADIUS(dotSize / 2.0f) // Perfect circle
								});
							}
						}

					}
				}
			}
		}
	};

	void __PromotionPicker__(App::AppState &appState) {
		if (appState.promotionToSquare == 0) return;

		constexpr Clay_Color COLOR_BACKDROP = {0, 0, 0, 160};
		constexpr Clay_Color COLOR_PANEL = {235, 235, 235, 255};
		constexpr Clay_Color COLOR_CELL = {215, 215, 215, 255};
		constexpr Clay_Color COLOR_CELL_HOVER = {180, 180, 180, 255};

		float windowW = (float)appState.Options.windowWidth;
		float windowH = (float)appState.Options.windowHeight;


		float panelWidth = PROMO_CHOICE_COUNT * PROMO_CELL_SIZE(windowW, windowH) + (PROMO_CHOICE_COUNT - 1) * PROMO_CELL_GAP(windowW, windowH) + PROMO_PANEL_PADDING(windowW, windowH) * 2.0f;
		float panelHeight = PROMO_CELL_SIZE(windowW, windowH) + PROMO_PANEL_PADDING(windowW, windowH) * 2.0f;
		float panelX = (windowW - panelWidth) / 2.0f;
		float panelY = (windowH - panelHeight) / 2.0f;

		int hoveredChoice = App::GetPromotionChoiceFromMouse(appState.mouseX, appState.mouseY, windowW, windowH);
		uint8_t promotingColor = GET_PIECE_COLOR(appState.chessBoard.PieceDetails(appState.promotionFromSquare));
		uint8_t choicePieces[] = {
			App::ChessEngine::QUEEN, App::ChessEngine::ROOK,
			App::ChessEngine::BISHOP, App::ChessEngine::KNIGHT
		};

		CLAY(CLAY_ID("PromotionBackdrop"), {
			.layout = { .sizing = { .width = CLAY_SIZING_GROW(), .height = CLAY_SIZING_GROW() } },
			.backgroundColor = COLOR_BACKDROP,
			.floating = {
				.offset = { .x = 0, .y = 0 },
				.zIndex = 200,
				.pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH,
				.attachTo = CLAY_ATTACH_TO_PARENT,
			},
		});

		CLAY(CLAY_ID("PromotionPanel"), {
			.layout = {
				.sizing = { .width = CLAY_SIZING_FIXED(panelWidth), .height = CLAY_SIZING_FIXED(panelHeight) },
				.padding = CLAY_PADDING_ALL((uint16_t)PROMO_PANEL_PADDING(windowW, windowH)),
				.childGap = (uint16_t)PROMO_CELL_GAP(windowW, windowH),
				.layoutDirection = CLAY_LEFT_TO_RIGHT,
			},
			.backgroundColor = COLOR_PANEL,
			.cornerRadius = CLAY_CORNER_RADIUS(12),
			.floating = {
				.offset = { .x = panelX, .y = panelY },
				.zIndex = 201,
				.pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH,
				.attachTo = CLAY_ATTACH_TO_PARENT,
			},
		}) {
			for (int i = 0; i < PROMO_CHOICE_COUNT; ++i) {
				Clay_Color currentCellColor = (i == hoveredChoice) ? COLOR_CELL_HOVER : COLOR_CELL;
				CLAY(CLAY_IDI("PromotionChoice", i), {
					.layout = {
						.sizing = { .width = CLAY_SIZING_FIXED(PROMO_CELL_SIZE(windowW, windowH)), .height = CLAY_SIZING_FIXED(PROMO_CELL_SIZE(windowW, windowH)) },
						.childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
					},
					.backgroundColor = currentCellColor,
					.cornerRadius = CLAY_CORNER_RADIUS(6),
				}) {
					SDL_Texture *tex = appState.pieceTextures[choicePieces[i] | promotingColor];
					if (tex) {
						float iconSize = PROMO_CELL_SIZE(windowW, windowH) * PIECE_SIZE_PERCENT;
						CLAY(CLAY_IDI("PromotionIcon", i), {
							.layout = { .sizing = { .width = CLAY_SIZING_FIXED(iconSize), .height = CLAY_SIZING_FIXED(iconSize) } },
							.image = { .imageData = tex },
						});
					}
				}
			}
		}
	}

	Clay_RenderCommandArray ClayCreateLayout(App::AppState &appState, float deltaTime) {
		Clay_BeginLayout();

		CLAY_AUTO_ID({
			.layout = {
				.sizing = {
					.width = CLAY_SIZING_GROW(),
					.height = CLAY_SIZING_GROW(),
				},
				.childAlignment = {
					.x = CLAY_ALIGN_X_CENTER,
					.y = CLAY_ALIGN_Y_CENTER
				}
			}
		}) {
			__ChessBoard_And_Piece__(appState);

			// Render dragged piece inside the main container and explicitly attach it to the parent
			if (appState.isDragging && appState.selectedSquare != 0) {
				uint8_t draggedPiece = appState.chessBoard.PieceDetails(appState.selectedSquare);
				if (draggedPiece != App::ChessEngine::EMPTY) {
					float boardSize = fmin(appState.Options.windowHeight, appState.Options.windowWidth) * BOARD_SIZE_PERCENT;
					float squareSize = (boardSize - BOARD_OUTER_PADDING(appState.Options.windowHeight, appState.Options.windowWidth) * 2) / 8.0f;
					float pieceSize = squareSize * PIECE_SIZE_PERCENT;

					CLAY(CLAY_ID("DraggedPiece"), {
						.layout = {
							.sizing = { .width = CLAY_SIZING_FIXED(pieceSize), .height = CLAY_SIZING_FIXED(pieceSize) }
						},
						.image = { .imageData = appState.pieceTextures[draggedPiece] },
						.floating = {
							.offset = { .x = appState.mouseX - (pieceSize / 2.0f), .y = appState.mouseY - (pieceSize / 2.0f) },
							.zIndex = 100,
							.pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH,
							.attachTo = CLAY_ATTACH_TO_PARENT,
						},
					});
				}
			}

			__PromotionPicker__(appState);
		}

		return Clay_EndLayout(deltaTime);
	}

	void HandleClayErrors(Clay_ErrorData errorData) {
		switch (errorData.errorType) {
			case CLAY_ERROR_TYPE_ELEMENTS_CAPACITY_EXCEEDED: {
				g_reinit_clay = true;
				Clay_SetMaxElementCount(Clay_GetMaxElementCount() * 2);
				break;
			}

			case CLAY_ERROR_TYPE_TEXT_MEASUREMENT_CAPACITY_EXCEEDED: {
				g_reinit_clay = true;
				Clay_SetMaxMeasureTextCacheWordCount(Clay_GetMaxMeasureTextCacheWordCount() * 2);
				break;
			}

			default: {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "%s", errorData.errorText.chars);
				break;
			}
		}
	}
};


SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[]) {
	(void) argc; (void) argv; // To suppress unused var error

	if (!TTF_Init()) {
		return SDL_APP_FAILURE;
	}

	if (!SDL_SetAppMetadata(METADATA_NAME, METADATA_VERSION, METADATA_IDENTIFIER)) {
		return SDL_APP_FAILURE;
	}

	for (auto metaData: metaDatas) {
		if (!SDL_SetAppMetadataProperty(metaData.key, metaData.value)) {
			return SDL_APP_FAILURE;
		}
	}

	auto *appState = static_cast<App::AppState*>(SDL_calloc(1, sizeof(App::AppState)));
	if (!appState) {
		return SDL_APP_FAILURE;
	}
	*appstate = appState;

	appState->chessBoard.SetBoard();
	// DRAW:
	// appState->chessBoard.SetBoard("8/5k2/8/3K4/8/8/8/8 w - - 0 1");
	// Stalement:
	// appState->chessBoard.SetBoard("7k/5Q2/8/8/8/8/8/4K3 b - - 0 1");
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		return SDL_APP_FAILURE;
	}

	if (!SDL_CreateWindowAndRenderer(
		TITLE,
		appState->Options.windowWidth,
		appState->Options.windowHeight,
		SDL_WINDOW_RESIZABLE,
		&appState->window,
		&appState->rendererData.renderer
	)) {
		return SDL_APP_FAILURE;
	}
	App::LoadChessPieces(appState);

	Clay::g_reinit_clay = false;
	uint64_t clayRequiredMemory = Clay_MinMemorySize();
	appState->clayArenaMemory = SDL_malloc(clayRequiredMemory);
	Clay_Arena clayArena = Clay_CreateArenaWithCapacityAndMemory(clayRequiredMemory, appState->clayArenaMemory);

	Clay_Initialize(
		clayArena,
		Clay_Dimensions{ (float)appState->Options.windowWidth, (float)appState->Options.windowHeight },
		Clay_ErrorHandler { Clay::HandleClayErrors, NULL }
	);

	appState->rendererData.fonts = static_cast<TTF_Font**>(SDL_malloc(sizeof(TTF_Font*) * TOTAL_FONTS_LOADED));
	for (int i = 0; i < TOTAL_FONTS_LOADED; i++) {
		appState->rendererData.fonts[i] = nullptr;
	}

	std::string fontPath = (Assets() / "fonts" / "JetBrainsMonoNerdFont-Regular.ttf").string();
	appState->rendererData.fonts[FONT_ID_24_PX] = TTF_OpenFont(fontPath.c_str(), 24 * 3);

	for (int i = 0; i < TOTAL_FONTS_LOADED; i++) {
		if (!appState->rendererData.fonts[i]) {
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Font loading failed! Path checked: %s. Error: %s", fontPath.c_str(), SDL_GetError());
			return SDL_APP_FAILURE;
		}
	}

	Clay_SetMeasureTextFunction(Clay::SDL_MeasureText, appState->rendererData.fonts);

	SDL_SetRenderVSync(appState->rendererData.renderer, appState->Options.vsync);
	SDL_SetDefaultTextureScaleMode(appState->rendererData.renderer, SDL_SCALEMODE_LINEAR);
	return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) {
	auto *appState = static_cast<App::AppState*>(appstate);

	switch (event->type) {
		case SDL_EVENT_QUIT: {
			return SDL_APP_SUCCESS;
		}

		case SDL_EVENT_KEY_DOWN: {
			SDL_Keycode sym = event->key.key;
			switch (sym) {
				case SDLK_ESCAPE: {
					return SDL_APP_SUCCESS;
				}

				case SDLK_S: {
					SDL_Log("FEN Current State: %s\n", appState->chessBoard.GetFEN().c_str());
					SDL_SetClipboardText(appState->chessBoard.GetFEN().c_str());
				}
			}
			break;
		}

		case SDL_EVENT_WINDOW_RESIZED: {
			appState->Options.windowWidth = event->window.data1;
			appState->Options.windowHeight = event->window.data2;

			Clay_SetLayoutDimensions(Clay_Dimensions{ (float)event->window.data1, (float)event->window.data2 });
			break;
		}

		case SDL_EVENT_MOUSE_MOTION: {
			appState->mouseX = event->motion.x;
			appState->mouseY = event->motion.y;
			break;
		}

		case SDL_EVENT_MOUSE_BUTTON_DOWN: {
			if (event->button.button == SDL_BUTTON_LEFT) {
				appState->mouseLeftDown = true;

				// Intercept clicks if promotion UI is active
				if (appState->promotionToSquare != 0) {
					int choice = App::GetPromotionChoiceFromMouse(appState->mouseX, appState->mouseY, appState->Options.windowWidth, appState->Options.windowHeight);

					if (choice != -1) {
						// Order matters! this is a copy of another variable of same name.
						// DON'T CHANGE
						uint8_t choicePieces[] = {
							App::ChessEngine::QUEEN, App::ChessEngine::ROOK,
							App::ChessEngine::BISHOP, App::ChessEngine::KNIGHT
						};
						CompletePromotion(appState, choicePieces[choice]);
					} else {
						// Clicked outside the picker, cancel the promotion
						CancelPendingPromotion(appState);
					}

					// Break out entirely so we don't accidentally select a piece behind the UI
					break;
				}

				// Board Interaction:
				int sq = App::GetSquareFromMouse(appState->mouseX, appState->mouseY, appState->Options.windowWidth, appState->Options.windowHeight, appState->chessBoard.whites_turn_to_move || !appState->Options.flipBoardOnMoveSwitch);
				if (sq != 0) {
					if (appState->selectedSquare == 0) {
						uint8_t pieceDetails = appState->chessBoard.PieceDetails(sq);
						if (GET_PIECE_TYPE(pieceDetails) != App::ChessEngine::EMPTY) {
							bool isWhitePiece = (GET_PIECE_COLOR(pieceDetails) == App::ChessEngine::WHITE);
							if (isWhitePiece == appState->chessBoard.whites_turn_to_move) {
								appState->selectedSquare = sq;
								appState->isDragging = true;
							}
						}
					} else {
						if (sq == appState->selectedSquare) {
							appState->isDragging = true;
						} else {
							MovePieces(appState, sq);
						}
					}
				} else {
					appState->selectedSquare = 0;
				}
			}
			break;
		}

		case SDL_EVENT_MOUSE_BUTTON_UP: {
			if (event->button.button == SDL_BUTTON_LEFT) {
				appState->mouseLeftDown = false;
				if (appState->isDragging) {
					appState->isDragging = false;
					int sq = App::GetSquareFromMouse(appState->mouseX, appState->mouseY, appState->Options.windowWidth, appState->Options.windowHeight, appState->chessBoard.whites_turn_to_move || !appState->Options.flipBoardOnMoveSwitch);

					if (sq != 0 && sq != appState->selectedSquare) {
						MovePieces(appState, sq);
					}
				}
			}
			break;
		}

		case SDL_EVENT_MOUSE_WHEEL: {
			// Dont really need this, but maybe will IDK and IDC
			// Just Clay needs this so f*ck it
			Clay_UpdateScrollContainers(true, Clay_Vector2{ event->wheel.x, event->wheel.y }, 0.01f);
			break;
		}

		default: break;
	}

	return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void *appstate) {
	auto *appState = static_cast<App::AppState*>(appstate);

	static Uint64 past = 0;
	constexpr Uint64 NS_PER_SECOND = 1'000'000'000;
	constexpr Uint64 TARGET_FRAME_TIME_MS = NS_PER_SECOND / FPS;

	Uint64 now = SDL_GetTicksNS();
	Uint64 dt_ns = now - past;
	past = now;
	float dt_s = static_cast<float>(dt_ns) / static_cast<float>(NS_PER_SECOND);

	SDL_SetRenderDrawColor(appState->rendererData.renderer, 0, 0, 0, 255);
	SDL_RenderClear(appState->rendererData.renderer);
	Clay_SetPointerState(Clay_Vector2{ appState->mouseX, appState->mouseY }, appState->mouseLeftDown);
	Clay_RenderCommandArray renderCommands = Clay::ClayCreateLayout(*appState, dt_s);
	SDL_Clay_RenderClayCommands(&appState->rendererData, &renderCommands);
	SDL_RenderPresent(appState->rendererData.renderer);

	Uint64 elapsed = SDL_GetTicksNS() - now;
	if (elapsed < TARGET_FRAME_TIME_MS) {
		SDL_DelayNS(TARGET_FRAME_TIME_MS - elapsed);
	}
	return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void *appstate, SDL_AppResult result) {
	if (result != SDL_APP_SUCCESS) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Application failed to run");
	}

	App::AppState *state = static_cast<App::AppState*>(appstate);
	if (state) {
		for (int i = 0; i < 16; ++i) {
			if (state->pieceTextures[i]) {
				SDL_DestroyTexture(state->pieceTextures[i]);
			}
		}

		if (state->rendererData.renderer) {
			SDL_DestroyRenderer(state->rendererData.renderer);
		}

		if (state->window) {
			SDL_DestroyWindow(state->window);
		}

		if (state->rendererData.fonts) {
			SDL_free(state->rendererData.fonts);
		}

		if (state->rendererData.textEngine) {
			TTF_DestroyRendererTextEngine(state->rendererData.textEngine);
		}

		if (state->clayArenaMemory) {
			SDL_free(state->clayArenaMemory);
		}

		SDL_free(state);
	}

	TTF_Quit();
}