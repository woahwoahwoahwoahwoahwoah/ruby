#pragma once
#include "MoveStudy.h"
#include <QString>

struct Idea {
    int weight = 0;
    bool tactical = false;
    QString brief;
    QString full;
    QString detail;
    ruby::Bitboard about = 0;
};

std::vector<Idea> tacticalIdeas(const MoveStudy& study);
std::vector<Idea> strategicIdeas(const MoveStudy& study);

QString wordFor(ruby::PieceType piece);
QString wordFor(ruby::Color side);
QString wordFor(ruby::Square square);
QString plural(ruby::PieceType piece);
QString fileOf(ruby::Square square);
QString pieceOn(const ruby::Position& position, ruby::Square square);
QString namesOf(const ruby::Position& position, ruby::Bitboard squares);
QString placesOf(const ruby::Position& position, ruby::Bitboard squares);
QString notation(const ruby::Position& position, ruby::Move move);
QString listOf(const QStringList& items);
QString spoilsOf(const PieceCounts& pieces);
