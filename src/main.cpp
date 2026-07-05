#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <SDL3_image/SDL_image.h>

#include <filesystem>
#include <cstdint>
#include <cmath>
#define CLAY_IMPLEMENTATION
#include "clay.h"
#include "clay_renderer_SDL3.c"

#define METADATA_TYPE_STRING "APP/GAME"
#define METADATA_NAME "PLACEHOLDER"
#define METADATA_IDENTIFIER "PLACEHOLDER"
#define METADATA_VERSION "0.0.1"
#define TITLE "PLACEHOLDER"
#define UNPACK_COLOR(rgba) rgba.r, rgba.g, rgba.b, rgba.a
#define FPS 24.0f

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

#define BOARD_SIZE_PERCENT 0.9f
#define BOARD_OUTER_PADDING 10

namespace App {
	class ChessEngine {
		private:
			#define GET_PIECE_TYPE(pieceDetails) (pieceDetails & 0b0111)
			#define GET_PIECE_COLOR(pieceDetails) (pieceDetails & 0b1000)

			uint64_t boardData[4]; // 1 nibble for each square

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

			inline bool isMoveValid(int from, int to) {
				// Valid Square or not:
				if (from == to || from < 1 || from > 64 || to < 1 || to > 64) {
					return false;
				}

				uint8_t pieceDetails = PieceDetails(from);
				uint8_t targetPieceDetails = PieceDetails(to);

				uint8_t pieceColor = GET_PIECE_COLOR(pieceDetails);
				uint8_t pieceType = GET_PIECE_TYPE(pieceDetails);

				uint8_t targetPieceColor = GET_PIECE_COLOR(targetPieceDetails);
				uint8_t targetPieceType = GET_PIECE_TYPE(targetPieceColor);

				// If own's piece, select that piece and disallow
				// 	Because EMPTY and BLACK both have same value, you have to check if its not empty:
				if (targetPieceColor == pieceColor && targetPieceDetails != EMPTY) {
					return false;
				}

				// Check if path between TO and FROM is valid or not
				// Caveet: Knight is f*cking with me

				return true;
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

			enum: uint8_t {
				VALUE_KING = 0,
				VALUE_QUEEN = 7,
				VALUE_KNIGHT = 3,
				VALUE_BISHOP = 3,
				VALUE_ROOK = 5,
				VALUE_PAWN = 1
			};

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

			bool MovePiece(int from, int to) {
				// can be moved? True: False
				if (!isMoveValid(from, to)){
					return false;
				}

				uint8_t piece = PieceDetails(from);
				setPiece(to, piece);
				setPiece(from, EMPTY);
				return true;
			}

			void SetBoardClassical() {
				// Set all bits to 0:
				for (int i = 0; i < 4; ++i) boardData[i] = 0;

				for (int i = 9; i <= 16; i++) setPiece(i, PAWN | WHITE);
				setPiece(1, ROOK | WHITE);
				setPiece(2, KNIGHT | WHITE);
				setPiece(3, BISHOP | WHITE);
				setPiece(4, QUEEN | WHITE);
				setPiece(5, KING | WHITE);
				setPiece(6, BISHOP | WHITE);
				setPiece(7, KNIGHT | WHITE);
				setPiece(8, ROOK | WHITE);

				for (int i = 49; i <= 56; i++) setPiece(i, PAWN);
				setPiece(57, ROOK | BLACK);
				setPiece(58, KNIGHT | BLACK);
				setPiece(59, BISHOP | BLACK);
				setPiece(60, QUEEN | BLACK);
				setPiece(61, KING | BLACK);
				setPiece(62, BISHOP | BLACK);
				setPiece(63, KNIGHT | BLACK);
				setPiece(64, ROOK | BLACK);

				whites_turn_to_move = true;
			}
	};

	struct AppState {
		void* clayArenaMemory;

		Clay_SDL3RendererData rendererData;
		SDL_Window *window;

		struct Options {
			int windowWidth = 800;
			int windowHeight = 800;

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

		SDL_Texture* pieceTextures[16]; // Texture cache for pieces
	};

	inline int GetSquareFromMouse(float x, float y, float windowW, float windowH, bool isWhitePerspective = true) {
		float boardSize = fmin(windowH, windowW) * BOARD_SIZE_PERCENT;
		uint16_t padding = BOARD_OUTER_PADDING;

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

	void LoadChessPieces(AppState* appState) {
		// Lambda Function:
		auto loadPiece = [&](uint8_t type, const char* filename) {
			std::string fullPath = (Assets() / "cburnett" / filename).string();
			appState->pieceTextures[type] = IMG_LoadTexture(appState->rendererData.renderer, fullPath.c_str());
			if (!appState->pieceTextures[type]) {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to load SVG %s: %s", fullPath.c_str(), SDL_GetError());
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

	void __ChessBoard__(App::AppState &appState) {
		constexpr Clay_Color COLOR_BLACK = {181, 136, 99, 255};
		constexpr Clay_Color COLOR_WHITE = {240, 217, 181, 255};
		Clay_Color COLOR_WHITE_SQUARE = COLOR_WHITE;
		Clay_Color COLOR_DARK_SQUARE = COLOR_BLACK;
		Clay_Color COLOR_CHESS_BOARD_BG = {100, 100, 100, 255};

		float boardSize = fmin(appState.Options.windowHeight, appState.Options.windowWidth) * BOARD_SIZE_PERCENT;
		float squareSize = (boardSize - (BOARD_OUTER_PADDING * 2.0f)) / 8.0f;

		CLAY(CLAY_ID("Board"), {
			.layout = {
				.sizing = {
					.width = CLAY_SIZING_FIXED(boardSize),
					.height = CLAY_SIZING_FIXED(boardSize)
				},
				.padding = CLAY_PADDING_ALL(BOARD_OUTER_PADDING),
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
						int displayRow = isWhitePerspective ? row : (7 - row);
						int displayCol = isWhitePerspective ? col : (7 - col);

						bool isLight = (displayRow + displayCol) % 2 == 0;
						int squareIndex = (7 - displayRow) * 8 + displayCol + 1;

						uint8_t piece = appState.chessBoard.PieceDetails(squareIndex);
						bool isSelected = (squareIndex == appState.selectedSquare);

						Clay_Color squareColor = isLight ? COLOR_WHITE_SQUARE : COLOR_DARK_SQUARE;
						if (isSelected) {
							squareColor = { 255, 255, 100, 255 }; // Yellow highlight
						}

						CLAY(CLAY_IDI("Column", squareIndex), {
							.layout = {
								.sizing = { .width = CLAY_SIZING_FIXED(squareSize), .height = CLAY_SIZING_FIXED(squareSize) },
								.childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
							},
							.backgroundColor = squareColor
						}) {
							// Only render the piece if it exists AND is not actively being dragged
							if (piece != App::ChessEngine::EMPTY && !(isSelected && appState.isDragging)) {
								SDL_Texture* pieceTexture = appState.pieceTextures[piece];
								if (pieceTexture) {
									float pieceSize = squareSize * 0.85f;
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
						}

					}
				}
			}
		}
	};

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
			__ChessBoard__(appState);

			// Render dragged piece inside the main container and explicitly attach it to the parent
			if (appState.isDragging && appState.selectedSquare != 0) {
				uint8_t draggedPiece = appState.chessBoard.PieceDetails(appState.selectedSquare);
				if (draggedPiece != App::ChessEngine::EMPTY) {
					float boardSize = fmin(appState.Options.windowHeight, appState.Options.windowWidth) * BOARD_SIZE_PERCENT;
					float squareSize = (boardSize - BOARD_OUTER_PADDING * 2) / 8.0f;
					float pieceSize = squareSize * 0.85f;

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

	appState->chessBoard.SetBoardClassical();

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

	appState->rendererData.fonts = static_cast<TTF_Font**>(SDL_malloc(sizeof(TTF_Font*) * 10));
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
			if (sym == SDLK_ESCAPE) {
				return SDL_APP_SUCCESS;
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
				int sq = App::GetSquareFromMouse(appState->mouseX, appState->mouseY, appState->Options.windowWidth, appState->Options.windowHeight, appState->chessBoard.whites_turn_to_move);

				if (sq != 0) {
					if (appState->selectedSquare == 0) {
						uint8_t piece = appState->chessBoard.PieceDetails(sq);
						if (piece != App::ChessEngine::EMPTY) {
							bool isWhitePiece = (GET_PIECE_COLOR(piece) == App::ChessEngine::WHITE);
							if (isWhitePiece == appState->chessBoard.whites_turn_to_move) {
								appState->selectedSquare = sq;
								appState->isDragging = true;
							}
						}
					} else {
						if (sq == appState->selectedSquare) {
							appState->isDragging = true;
						} else {
							if (appState->chessBoard.MovePiece(appState->selectedSquare, sq)) {
								// TODO: Move is valid so save to a global data set describing state of the game
								appState->chessBoard.whites_turn_to_move = !appState->chessBoard.whites_turn_to_move;
							}

							// TODO: Which version I need:
							// 	if the line is added inside the prev if, on wrong move selection off
							appState->selectedSquare = 0;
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
					int sq = App::GetSquareFromMouse(appState->mouseX, appState->mouseY, appState->Options.windowWidth, appState->Options.windowHeight, appState->chessBoard.whites_turn_to_move);

					if (sq != 0 && sq != appState->selectedSquare) {
						if (appState->chessBoard.MovePiece(appState->selectedSquare, sq)) {
							// TODO: Move is valid so save to a global data set describing state of the game
							appState->chessBoard.whites_turn_to_move = !appState->chessBoard.whites_turn_to_move;
						}
						appState->selectedSquare = 0;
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