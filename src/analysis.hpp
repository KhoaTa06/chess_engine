#pragma once

#include "chess.hpp"

// The CLI accepts four-field EPD positions as well as six-field FENs.
chess::Position readPosition(const std::string& fen);
void replayMove(chess::Position& position, const std::string& text);
int analysisCommand(int argc, char** argv);
