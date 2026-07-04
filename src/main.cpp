#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <SDL3_image/SDL_image.h>

#include <filesystem>
#include <cstdint>
#include <cmath>
#include <vector>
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
	static const std::filesystem::path path = std::filesystem::path(SDL_GetBasePath()) / "resources";
	return path;
}

namespace App {
	class ChessEngine {
		private:
			uint64_t boardData[4];

			inline void setPiece(int square, uint8_t piece_details) {
				int idx = square - 1;
				int arrayIdx = idx / 16;
				int bitOffset = (idx % 16) * 4;

				boardData[arrayIdx] &= ~(0xFULL << bitOffset);
				boardData[arrayIdx] |= ((uint64_t)(piece_details & 0xFULL) << bitOffset);
			}

		public:
			enum: uint8_t {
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

			uint8_t turn = WHITE;
			int epSquare = 0;
			bool wKingCastle = true, wQueenCastle = true, bKingCastle = true, bQueenCastle = true;

			uint8_t PieceDetails(int square) const {
				int idx = square - 1;
				int arrayIdx = idx / 16;
				int bitOffset = (idx % 16) * 4;
				return (uint8_t)((boardData[arrayIdx] >> bitOffset) & 0xFULL);
			}

			void ResetBoard() {
				for (int i = 0; i < 4; ++i) boardData[i] = 0;
				turn = WHITE;
				epSquare = 0;
				wKingCastle = wQueenCastle = bKingCastle = bQueenCastle = true;

				for (int i = 9; i <= 16; i++) setPiece(i, PAWN | WHITE);
				setPiece(1, ROOK | WHITE); setPiece(2, KNIGHT | WHITE); setPiece(3, BISHOP | WHITE); setPiece(4, QUEEN | WHITE);
				setPiece(5, KING | WHITE); setPiece(6, BISHOP | WHITE); setPiece(7, KNIGHT | WHITE); setPiece(8, ROOK | WHITE);

				for (int i = 49; i <= 56; i++) setPiece(i, PAWN | BLACK);
				setPiece(57, ROOK | BLACK); setPiece(58, KNIGHT | BLACK); setPiece(59, BISHOP | BLACK); setPiece(60, QUEEN | BLACK);
				setPiece(61, KING | BLACK); setPiece(62, BISHOP | BLACK); setPiece(63, KNIGHT | BLACK); setPiece(64, ROOK | BLACK);
			}

			void ApplyMove(int from, int to) {
				uint8_t movingPiece = PieceDetails(from);
				uint8_t type = movingPiece & 0b0111;
				uint8_t color = movingPiece & 0b1000;
				int rFrom = (from - 1) / 8, cFrom = (from - 1) % 8;
				int rTo = (to - 1) / 8, cTo = (to - 1) % 8;

				if (type == PAWN && to == epSquare) {
					int capSquare = (rFrom * 8) + cTo + 1;
					setPiece(capSquare, EMPTY);
				}

				setPiece(to, movingPiece);
				setPiece(from, EMPTY);

				if (type == PAWN && (rTo == 0 || rTo == 7)) {
					setPiece(to, QUEEN | color);
				}

				if (type == KING && std::abs(cTo - cFrom) == 2) {
					if (cTo > cFrom) {
						setPiece(from + 1, ROOK | color); setPiece(from + 3, EMPTY);
					} else {
						setPiece(from - 1, ROOK | color); setPiece(from - 4, EMPTY);
					}
				}

				if (type == KING) {
					if (color == WHITE) { wKingCastle = wQueenCastle = false; }
					else { bKingCastle = bQueenCastle = false; }
				} else if (type == ROOK) {
					if (from == 1) wQueenCastle = false;
					if (from == 8) wKingCastle = false;
					if (from == 57) bQueenCastle = false;
					if (from == 64) bKingCastle = false;
				}

				if (type == PAWN && std::abs(rTo - rFrom) == 2) {
					epSquare = ((rFrom + (color == WHITE ? 1 : -1)) * 8) + cFrom + 1;
				} else {
					epSquare = 0;
				}

				turn = (turn == WHITE) ? BLACK : WHITE;
			}

			std::vector<int> GetPseudoLegalMoves(int sq, bool includeCastling = true) const {
				std::vector<int> moves;
				uint8_t piece = PieceDetails(sq);
				if (piece == EMPTY) return moves;

				uint8_t type = piece & 0b0111;
				uint8_t color = piece & 0b1000;
				int r = (sq - 1) / 8, c = (sq - 1) % 8;

				auto addIfValid = [&](int nr, int nc, bool &blocked) {
					if (nr < 0 || nr > 7 || nc < 0 || nc > 7) { blocked = true; return; }
					int nsq = nr * 8 + nc + 1;
					uint8_t target = PieceDetails(nsq);
					if (target == EMPTY) { moves.push_back(nsq); blocked = false; }
					else {
						if ((target & 0b1000) != color) moves.push_back(nsq);
						blocked = true;
					}
				};

				if (type == PAWN) {
					int dir = (color == WHITE) ? 1 : -1;
					if (r + dir >= 0 && r + dir <= 7) {
						if (PieceDetails((r + dir)*8 + c + 1) == EMPTY) {
							moves.push_back((r + dir)*8 + c + 1);
							if ((color == WHITE && r == 1) || (color == BLACK && r == 6)) {
								if (PieceDetails((r + 2*dir)*8 + c + 1) == EMPTY) {
									moves.push_back((r + 2*dir)*8 + c + 1);
								}
							}
						}
						for (int dc : {-1, 1}) {
							if (c + dc >= 0 && c + dc <= 7) {
								int nsq = (r + dir)*8 + (c + dc) + 1;
								uint8_t target = PieceDetails(nsq);
								if ((target != EMPTY && (target & 0b1000) != color) || nsq == epSquare) {
									moves.push_back(nsq);
								}
							}
						}
					}
				} else if (type == KNIGHT) {
					int dr[] = {-2, -2, -1, -1, 1, 1, 2, 2};
					int dc[] = {-1, 1, -2, 2, -2, 2, -1, 1};
					for(int i=0; i<8; ++i) { bool b; addIfValid(r+dr[i], c+dc[i], b); }
				} else if (type == BISHOP || type == ROOK || type == QUEEN) {
					int dr[] = {-1, -1, 1, 1, -1, 1, 0, 0};
					int dc[] = {-1, 1, -1, 1, 0, 0, -1, 1};
					int start = (type == ROOK) ? 4 : 0;
					int end = (type == BISHOP) ? 4 : 8;
					for (int i = start; i < end; ++i) {
						for (int step = 1; step < 8; ++step) {
							bool blocked = false;
							addIfValid(r + dr[i]*step, c + dc[i]*step, blocked);
							if (blocked) break;
						}
					}
				} else if (type == KING) {
					int dr[] = {-1, -1, -1, 0, 0, 1, 1, 1};
					int dc[] = {-1, 0, 1, -1, 1, -1, 0, 1};
					for(int i=0; i<8; ++i) { bool b; addIfValid(r+dr[i], c+dc[i], b); }

					if (includeCastling && !IsInCheck(color)) {
						if (color == WHITE) {
							if (wKingCastle && PieceDetails(6) == EMPTY && PieceDetails(7) == EMPTY) {
								if (!IsSquareAttacked(6, BLACK) && !IsSquareAttacked(7, BLACK)) moves.push_back(7);
							}
							if (wQueenCastle && PieceDetails(2) == EMPTY && PieceDetails(3) == EMPTY && PieceDetails(4) == EMPTY) {
								if (!IsSquareAttacked(3, BLACK) && !IsSquareAttacked(4, BLACK)) moves.push_back(3);
							}
						} else {
							if (bKingCastle && PieceDetails(62) == EMPTY && PieceDetails(63) == EMPTY) {
								if (!IsSquareAttacked(62, WHITE) && !IsSquareAttacked(63, WHITE)) moves.push_back(63);
							}
							if (bQueenCastle && PieceDetails(58) == EMPTY && PieceDetails(59) == EMPTY && PieceDetails(60) == EMPTY) {
								if (!IsSquareAttacked(59, WHITE) && !IsSquareAttacked(60, WHITE)) moves.push_back(59);
							}
						}
					}
				}
				return moves;
			}

			bool IsSquareAttacked(int sq, uint8_t attackerColor) const {
				for (int i = 1; i <= 64; ++i) {
					if (PieceDetails(i) != EMPTY && (PieceDetails(i) & 0b1000) == attackerColor) {
						std::vector<int> oppMoves = GetPseudoLegalMoves(i, false);
						for (int m : oppMoves) if (m == sq) return true;
					}
				}
				return false;
			}

			bool IsInCheck(uint8_t color) const {
				int kingSq = 0;
				for (int i = 1; i <= 64; ++i) {
					if (PieceDetails(i) == (KING | color)) { kingSq = i; break; }
				}
				if (!kingSq) return false;
				return IsSquareAttacked(kingSq, (color == WHITE) ? BLACK : WHITE);
			}

			std::vector<int> GetLegalMoves(int sq) const {
				std::vector<int> pseudo = GetPseudoLegalMoves(sq);
				std::vector<int> legal;
				uint8_t color = PieceDetails(sq) & 0b1000;
				for (int to : pseudo) {
					ChessEngine copy = *this;
					copy.ApplyMove(sq, to);
					if (!copy.IsInCheck(color)) {
						legal.push_back(to);
					}
				}
				return legal;
			}
	};

	struct AppState {
		void* clayArenaMemory;

		Clay_SDL3RendererData rendererData;
		SDL_Window *window;

		struct Options {
			int windowWidth;
			int windowHeight;
			bool vsync;
		} Options;

		float mouseX = -1.0f;
		float mouseY = -1.0f;
		bool mouseLeftDown = false;

		ChessEngine chessBoard;
		SDL_Texture* pieceTextures[16];

		int selectedSquare = 0;
		std::vector<int> possibleMoves;
	};

	void LoadChessPieces(AppState* appState) {
		auto loadPiece = [&](uint8_t type, const char* filename) {
			std::string fullPath = (Assets() / "cburnett" / filename).string();
			appState->pieceTextures[type] = IMG_LoadTexture(appState->rendererData.renderer, fullPath.c_str());
			if (!appState->pieceTextures[type]) {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Failed to load SVG %s: %s", fullPath.c_str(), SDL_GetError());
			}
		};

		loadPiece(ChessEngine::WHITE | ChessEngine::PAWN, "wP.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::KNIGHT, "wN.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::BISHOP, "wB.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::ROOK, "wR.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::QUEEN, "wQ.svg");
		loadPiece(ChessEngine::WHITE | ChessEngine::KING, "wK.svg");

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

		float boardSize = fmin(appState.Options.windowHeight, appState.Options.windowWidth) * 0.8f;
		uint16_t padding = 8;
		float squareSize = (boardSize - (padding * 2.0f)) / 8.0f;

		CLAY(CLAY_ID("Board"), {
			.layout = {
				.sizing = {
					.width = CLAY_SIZING_FIXED(boardSize),
					.height = CLAY_SIZING_FIXED(boardSize)
				},
				.padding = CLAY_PADDING_ALL(padding),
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
						bool isLight = (row + col) % 2 == 0;
						int squareIndex = (7 - row) * 8 + col + 1;

						bool isSelected = (appState.selectedSquare == squareIndex);
						bool isPossibleMove = false;
						for (int m : appState.possibleMoves) {
							if (m == squareIndex) isPossibleMove = true;
						}

						Clay_Color squareColor = isLight ? COLOR_WHITE_SQUARE : COLOR_DARK_SQUARE;
						if (isSelected) {
							squareColor = {210, 215, 100, 255};
						} else if (isPossibleMove) {
							squareColor = isLight ? Clay_Color{170, 210, 170, 255} : Clay_Color{130, 170, 130, 255};
						}

						uint8_t piece = appState.chessBoard.PieceDetails(squareIndex);

						CLAY(CLAY_IDI("Column", squareIndex), {
							.layout = {
								.sizing = { .width = CLAY_SIZING_FIXED(squareSize), .height = CLAY_SIZING_FIXED(squareSize) },
								.childAlignment = { .x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER }
							},
							.backgroundColor = squareColor
						}) {
							if (piece != App::ChessEngine::EMPTY) {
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
	(void) argc; (void) argv;

	if (!TTF_Init()) return SDL_APP_FAILURE;
	if (!SDL_SetAppMetadata(METADATA_NAME, METADATA_VERSION, METADATA_IDENTIFIER)) return SDL_APP_FAILURE;

	for (auto metaData: metaDatas) {
		if (!SDL_SetAppMetadataProperty(metaData.key, metaData.value)) return SDL_APP_FAILURE;
	}

	auto *appState = static_cast<App::AppState*>(SDL_calloc(1, sizeof(App::AppState)));
	if (!appState) return SDL_APP_FAILURE;

	*appstate = appState;
	appState->chessBoard.ResetBoard();
	appState->Options = {
		.windowWidth = 800,
		.windowHeight = 600,
		#ifndef FPS
			.vsync = true
		#endif
	};

	if (!SDL_Init(SDL_INIT_VIDEO)) return SDL_APP_FAILURE;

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

				float boardSize = std::fmin(appState->Options.windowHeight, appState->Options.windowWidth) * 0.8f;
				float padding = 8.0f;
				float squareSize = (boardSize - (padding * 2.0f)) / 8.0f;
				float startX = (appState->Options.windowWidth - boardSize) / 2.0f + padding;
				float startY = (appState->Options.windowHeight - boardSize) / 2.0f + padding;

				if (event->button.x >= startX && event->button.x <= startX + 8 * squareSize &&
					event->button.y >= startY && event->button.y <= startY + 8 * squareSize) {

					int col = (event->button.x - startX) / squareSize;
					int row = (event->button.y - startY) / squareSize;
					int clickedSquare = (7 - row) * 8 + col + 1;

					if (appState->selectedSquare == 0) {
						uint8_t piece = appState->chessBoard.PieceDetails(clickedSquare);
						if (piece != App::ChessEngine::EMPTY && (piece & 0b1000) == appState->chessBoard.turn) {
							appState->selectedSquare = clickedSquare;
							appState->possibleMoves = appState->chessBoard.GetLegalMoves(clickedSquare);
						}
					} else {
						bool isMove = false;
						for (int move : appState->possibleMoves) {
							if (move == clickedSquare) {
								appState->chessBoard.ApplyMove(appState->selectedSquare, clickedSquare);
								isMove = true;
								break;
							}
						}

						uint8_t piece = appState->chessBoard.PieceDetails(clickedSquare);
						if (!isMove && piece != App::ChessEngine::EMPTY && (piece & 0b1000) == appState->chessBoard.turn) {
							appState->selectedSquare = clickedSquare;
							appState->possibleMoves = appState->chessBoard.GetLegalMoves(clickedSquare);
						} else {
							appState->selectedSquare = 0;
							appState->possibleMoves.clear();
						}
					}
				}
			}
			break;
		}

		case SDL_EVENT_MOUSE_BUTTON_UP: {
			if (event->button.button == SDL_BUTTON_LEFT) appState->mouseLeftDown = false;
			break;
		}

		case SDL_EVENT_MOUSE_WHEEL: {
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

		if (state->rendererData.renderer) SDL_DestroyRenderer(state->rendererData.renderer);
		if (state->window) SDL_DestroyWindow(state->window);
		if (state->rendererData.fonts) SDL_free(state->rendererData.fonts);
		if (state->rendererData.textEngine) TTF_DestroyRendererTextEngine(state->rendererData.textEngine);
		if (state->clayArenaMemory) SDL_free(state->clayArenaMemory);
		SDL_free(state);
	}

	TTF_Quit();
}