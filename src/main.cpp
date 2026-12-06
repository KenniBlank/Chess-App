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
// 	- [x] Game Stack so that prev moves can be visualized (Currently saving all FEN move string itself Good Enough)
// 	- [ ] PGN: Prerequisite SAN
// 	- [ ] Import/Export the game
// - [ ] UI touch up
// 	- [ ] animations
// 	- [ ] captured pieces
// 	- [ ] txt's showing win/loss
//
// - [ ] Board Editor Mode
// 	- [ ] `CTRL + E` makes it so that you can edit the chess board
// 	- r = rook, n = knight, b = bishop, q = queen, k = king
// 	- C = white|black toggle
//
// - [ ] Archive it, May upgrade to use minMax AI for 1P game or even stockfish

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <SDL3_image/SDL_image.h>

#include <cmath>
#include <cstdint>

#include <filesystem>
#include <string>

#include "ChessEngine.hpp"

#define CLAY_IMPLEMENTATION
#include "clay.h"
#include "clay_renderer_SDL3.c"

#define METADATA_TYPE_STRING "APP/GAME"
#define METADATA_NAME "Simple 2P Chess"
#define METADATA_IDENTIFIER "com.PLACEHOLDER"
#define METADATA_VERSION "0.8.1"
#define TITLE "Chess Engine"
#define UNPACK_COLOR(rgba) rgba.r, rgba.g, rgba.b, rgba.a
#define FPS 60.0f

#define SCREEN_WIDTH 1000
#define SCREEN_HEIGHT SCREEN_WIDTH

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

#define BOARD_SIZE_PERCENT 0.99f // Window W/H * this
#define BOARD_OUTER_PADDING(windowH, windowW) static_cast<uint8_t>(fmin(windowH, windowW) * 0.01f)
#define PIECE_SIZE_PERCENT 0.85f // This is in regards to how big the square containing the piece is

#define PROMO_CELL_SIZE(windowW, windowH) static_cast<float>(fmin(windowH, windowW) * BOARD_SIZE_PERCENT / 8.0f)
#define PROMO_CELL_GAP(windowW, windowH) (BOARD_OUTER_PADDING(windowH, windowW) * 2)
#define PROMO_PANEL_PADDING(windowW, windowH) BOARD_OUTER_PADDING(windowH, windowW)
#define PROMO_CHOICE_COUNT 4

class ChessEditorAccessor {
	public:
		bool enabled = false;
		uint8_t which_color_piece = ChessEngine::WHITE;
		uint8_t which_piece = ChessEngine::PAWN;

		static void set(ChessEngine *chess, int sq, int pieceCode) {
			chess->setPiece(sq, pieceCode);
		}

		static void resetCastlingRights(ChessEngine *chess) {
			chess->whiteCanCastleKingSide = true;
			chess->whiteCanCastleQueenSide = true;
			chess->blackCanCastleKingSide = true;
			chess->blackCanCastleQueenSide = true;
		}
};

namespace App {
	struct AppState {
		void* clayArenaMemory;

		Clay_SDL3RendererData rendererData;
		SDL_Window *window;

		struct Options {
			int windowWidth = SCREEN_WIDTH;
			int windowHeight = SCREEN_HEIGHT;
			bool flipBoardOnMoveSwitch = false;

			#ifndef FPS
				bool vsync = true;
			#else
				bool vsync = false;
			#endif
		} Options;

		ChessEditorAccessor Editor;

		float mouseX = -1.0f;
		float mouseY = -1.0f;
		bool mouseLeftDown = false;

		ChessEngine chess;
		SDL_Cursor* pieceCursors[16]; // Cursor cache for editor mode
		SDL_Texture* pieceTextures[16]; // Texture cache for pieces

		// For moving pieces:
		int selectedSquare = 0;
		bool isDragging = false;

		// When a pawn move reaches the back rank, we pause here and show a piece picker instead of committing the move immediately
		// Both non-zero means "awaiting a promotion choice"
		int promotionFromSquare = 0;
		int promotionToSquare = 0;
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
		int screenWidth = appState->Options.windowWidth;
		int screenHeight = appState->Options.windowHeight;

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
			} else {
				SDL_SetTextureScaleMode(appState->pieceTextures[type], SDL_SCALEMODE_LINEAR);
			}

			// Rasterize a strictly sized 32x32 Surface for the OS Hardware Cursor
			SDL_IOStream* cursorStream = SDL_IOFromFile(fullPath.c_str(), "rb");
			if (cursorStream) {
				float boardSize = fmin(appState->Options.windowHeight, appState->Options.windowWidth) * BOARD_SIZE_PERCENT;
				float squareSize = (boardSize - (BOARD_OUTER_PADDING(appState->Options.windowHeight, appState->Options.windowWidth) * 2.0f)) / 8.0f;

				int cursorSize = squareSize;
				SDL_Surface* cursorSurface = IMG_LoadSizedSVG_IO(cursorStream, cursorSize, cursorSize);
				SDL_CloseIO(cursorStream);

				if (cursorSurface) {
					// Hotspot placed at exactly the center (16, 16)
					appState->pieceCursors[type] = SDL_CreateColorCursor(cursorSurface, cursorSize / 2, cursorSize / 2);
					SDL_DestroySurface(cursorSurface);
					if (!appState->pieceCursors[type]) {
						SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to create cursor for %s: %s", fullPath.c_str(), SDL_GetError());
					}
				}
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
		if (appState->chess.MovePiece(appState->promotionFromSquare, appState->promotionToSquare, chosenPieceType)) {
			uint8_t nextPlayerColor = appState->chess.whites_turn_to_move ? ChessEngine::WHITE : ChessEngine::BLACK;

			if (appState->chess.isCheckmate(nextPlayerColor)) {
				SDL_Log("Game Over: Checkmate!");
			} else if (appState->chess.isDraw()) {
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

		if (appState->chess.IsPromotionMove(from, sq)) {
			appState->promotionFromSquare = from;
			appState->promotionToSquare = sq;
			appState->selectedSquare = 0;
			return;
		}

		if (appState->chess.MovePiece(from, sq)) {
			// Evaluate game over conditions for the player whose turn it now is
			uint8_t nextPlayerColor = appState->chess.whites_turn_to_move ? ChessEngine::WHITE : ChessEngine::BLACK;

			// TODO: Update game state to freeze board / show victory/draw UI
			if (appState->chess.isCheckmate(nextPlayerColor)) {
				SDL_Log("Game Over: Checkmate!");
			} else if (appState->chess.isDraw()) {
				SDL_Log("Game Over: Draw!");
			}

			// Since the move is valid, adding this to history of moves:
			appState->chess.AddMoveToHistory();
		}
		appState->selectedSquare = 0;
	}

	void MoveHistory_StepBackward(AppState* appState) {
		if (appState->chess.historyIndex > 0) {
			appState->chess.historyIndex--;
			appState->chess.SetBoard(appState->chess.moveHistory[appState->chess.historyIndex]);
		}
	}

	void MoveHistory_StepForward(AppState* appState) {
		if ((appState->chess.historyIndex + 1) < appState->chess.moveHistory.size()) {
			appState->chess.historyIndex++;
			appState->chess.SetBoard(appState->chess.moveHistory[appState->chess.historyIndex]);
		}
	}

	void SetCursor(AppState* appState) {
		if (!appState->Editor.enabled) return;

		uint8_t selectedPiece = appState->Editor.which_color_piece | appState->Editor.which_piece;
		SDL_SetCursor(appState->pieceCursors[selectedPiece]);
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

	void __chess_And_Piece__(App::AppState &appState) {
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
			validMoves = appState.chess.getValidMoves(appState.selectedSquare);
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
						bool isWhitePerspective = appState.chess.whites_turn_to_move;
						// If black's turn, flip indices
						// If flipBoardOnMoveSwitch flag set true only
						int displayRow = (isWhitePerspective || !appState.Options.flipBoardOnMoveSwitch) ? row : (7 - row);
						int displayCol = (isWhitePerspective || !appState.Options.flipBoardOnMoveSwitch) ? col : (7 - col);

						bool isLight = (displayRow + displayCol) % 2 == 0;
						int squareIndex = (7 - displayRow) * 8 + displayCol + 1;

						uint8_t piece = appState.chess.PieceDetails(squareIndex);
						bool isSelected = (squareIndex == appState.selectedSquare);
						bool isValidMove = (validMoves & (1ULL << (squareIndex - 1))) != 0;

						Clay_Color squareColor = isLight ? COLOR_WHITE_SQUARE : COLOR_DARK_SQUARE;

						if (GET_PIECE_TYPE(piece) != ChessEngine::EMPTY) {
							if (appState.chess.isInCheck(GET_PIECE_COLOR(piece))) {
								if (appState.chess.isCheckmate(GET_PIECE_COLOR(piece))) {
									squareColor = COLOR_IN_CHECK;
								} else if (GET_PIECE_TYPE(piece) == ChessEngine::KING) {
									squareColor = COLOR_IN_CHECK;
								}
							} else if (appState.chess.isDraw()) {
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
							if (piece != ChessEngine::EMPTY && !(isSelected && appState.isDragging)) {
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

							// Render a subtle UI dot element for valid moves on empty squares and when not in editor mode
							if (!appState.Editor.enabled && isValidMove && piece == ChessEngine::EMPTY) {
								float dotSize = squareSize * 0.25f; // Make it a small centered circle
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
		uint8_t promotingColor = GET_PIECE_COLOR(appState.chess.PieceDetails(appState.promotionFromSquare));
		uint8_t choicePieces[] = {
			ChessEngine::QUEEN, ChessEngine::ROOK,
			ChessEngine::BISHOP, ChessEngine::KNIGHT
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
			__chess_And_Piece__(appState);

			// Render dragged piece inside the main container and explicitly attach it to the parent
			if (appState.isDragging && appState.selectedSquare != 0) {
				uint8_t draggedPiece = appState.chess.PieceDetails(appState.selectedSquare);
				if (draggedPiece != ChessEngine::EMPTY) {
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

	appState->chess.SetBoard("3k4/8/8/8/8/8/8/R2K3R w - - 0 1");
	// DRAW:
	// appState->chess.SetBoard("8/5k2/8/3K4/8/8/8/8 w - - 0 1");
	// Stalement:
	// appState->chess.SetBoard("7k/5Q2/8/8/8/8/8/4K3 b - - 0 1");
	appState->chess.AddMoveToHistory();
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
	static bool isCTRLDown = false;
	auto *appState = static_cast<App::AppState*>(appstate);

	switch (event->type) {
		case SDL_EVENT_QUIT: {
			return SDL_APP_SUCCESS;
		}

		case SDL_EVENT_KEY_DOWN: {
			SDL_Keycode sym = event->key.key;
			switch (sym) {
				case SDLK_LCTRL:
				case SDLK_RCTRL: {
					isCTRLDown = true;
					break;
				}

				case SDLK_ESCAPE: {
					return SDL_APP_SUCCESS;
				}

				case SDLK_S: {
					SDL_Log("FEN Current State: %s\n", appState->chess.GetFEN().c_str());
					SDL_SetClipboardText(appState->chess.GetFEN().c_str());
					break;
				}

				// --------------------------------------------------------------------------
				// 			Board Editor Mode
				// --------------------------------------------------------------------------
				case SDLK_E: {
					if (isCTRLDown) {
						appState->Editor.enabled = !appState->Editor.enabled;
						SDL_Log("Editor Mode: %s\n", appState->Editor.enabled ? "enabled" : "disabled");
						SDL_SetCursor(SDL_GetDefaultCursor());
					}

					if (appState->Editor.enabled) {
						appState->Editor.which_piece = ChessEngine::EMPTY;
						SDL_SetCursor(SDL_GetDefaultCursor());
						SDL_Log("Editor Mode: set piece to EMPTY\n");
					}
					break;
				}

				case SDLK_C: {
					if (appState->Editor.enabled) {
						appState->Editor.which_color_piece = appState->Editor.which_color_piece == ChessEngine::WHITE ? ChessEngine::BLACK : ChessEngine::WHITE;
						SetCursor(appState);
					}
					break;
				}

				case SDLK_P: {
					if (appState->Editor.enabled) {
						appState->Editor.which_piece = ChessEngine::PAWN;
						SetCursor(appState);
					}
					break;
				}

				case SDLK_N: {
					if (appState->Editor.enabled) {
						appState->Editor.which_piece = ChessEngine::KNIGHT;
						SetCursor(appState);
					}
					break;
				}

				case SDLK_B: {
					if (appState->Editor.enabled) {
						appState->Editor.which_piece = ChessEngine::BISHOP;
						SetCursor(appState);
					}
					break;
				}

				case SDLK_R: {
					if (appState->Editor.enabled) {
						appState->Editor.which_piece = ChessEngine::ROOK;
						SetCursor(appState);
					}
					break;
				}

				case SDLK_Q: {
					if (appState->Editor.enabled) {
						appState->Editor.which_piece = ChessEngine::QUEEN;
						SetCursor(appState);
					}
					break;
				}

				case SDLK_K: {
					if (appState->Editor.enabled) {
						appState->Editor.which_piece = ChessEngine::KING;
						SetCursor(appState);
					}
					break;
				}

				case SDLK_M: {
					// Switch which side to play
					if (appState->Editor.enabled) {
						appState->chess.whites_turn_to_move = !appState->chess.whites_turn_to_move;
					}
					break;
				}
				// --------------------------------------------------------------------------

				case SDLK_DOWN:
				case SDLK_LEFT: {
					MoveHistory_StepBackward(appState);
					break;
				}

				case SDLK_UP:
				case SDLK_RIGHT: {
					MoveHistory_StepForward(appState);
					break;
				}
			}
			break;
		}

		case SDL_EVENT_KEY_UP: {
			SDL_Keycode sym = event->key.key;
			switch (sym) {
				case SDLK_LCTRL:
				case SDLK_RCTRL: {
					isCTRLDown = false;
					break;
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
				bool isWhiteAtBottom = appState->chess.whites_turn_to_move || !appState->Options.flipBoardOnMoveSwitch;

				if (appState->Editor.enabled) {
					int sq = App::GetSquareFromMouse(appState->mouseX, appState->mouseY, appState->Options.windowWidth, appState->Options.windowHeight, isWhiteAtBottom);
					appState->Editor.set(&appState->chess, sq, appState->Editor.which_color_piece | appState->Editor.which_piece);
					appState->Editor.resetCastlingRights(&appState->chess);
					break;
				}

				// Intercept clicks if promotion UI is active
				if (appState->promotionToSquare != 0) {
					int choice = App::GetPromotionChoiceFromMouse(appState->mouseX, appState->mouseY, appState->Options.windowWidth, appState->Options.windowHeight);

					if (choice != -1) {
						// Order matters! this is a copy of another variable of same name.
						// DON'T CHANGE
						uint8_t choicePieces[] = {
							ChessEngine::QUEEN, ChessEngine::ROOK,
							ChessEngine::BISHOP, ChessEngine::KNIGHT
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
				int sq = App::GetSquareFromMouse(appState->mouseX, appState->mouseY, appState->Options.windowWidth, appState->Options.windowHeight, appState->chess.whites_turn_to_move || !appState->Options.flipBoardOnMoveSwitch);
				if (sq != 0) {
					if (appState->selectedSquare == 0) {
						uint8_t pieceDetails = appState->chess.PieceDetails(sq);
						if (GET_PIECE_TYPE(pieceDetails) != ChessEngine::EMPTY) {
							bool isWhitePiece = (GET_PIECE_COLOR(pieceDetails) == ChessEngine::WHITE);
							if (isWhitePiece == appState->chess.whites_turn_to_move) {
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
				if (appState->Editor.enabled) {
					break;
				}

				if (appState->isDragging) {
					appState->isDragging = false;

					bool isWhiteAtBottom = appState->chess.whites_turn_to_move || !appState->Options.flipBoardOnMoveSwitch;
					int sq = App::GetSquareFromMouse(appState->mouseX, appState->mouseY, appState->Options.windowWidth, appState->Options.windowHeight, isWhiteAtBottom);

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

			if (state->pieceCursors[i]) {
				SDL_DestroyCursor(state->pieceCursors[i]);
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