#include "Persona.h"
#include <QCoreApplication>
#include <algorithm>
#include <cmath>

using ruby::Chance;
using ruby::Humanization;
using ruby::Personality;

namespace {
constexpr int LongestStay = 5;
constexpr quint64 Errors = ~quint64(0);
constexpr double Furthest = 1.6;
constexpr double MostChange = 50;
constexpr double Noticeable = 0.4;
constexpr int MoodsNamed = 2;

enum Mood { Bold, Sharp, Original, Patient };
using Moods = std::array<double, 4>;

struct Influence {
    int Personality::*trait;
    Moods weights;
};
constexpr Influence Influences[] = {
    {&Personality::attack, {30, 5, 0, -5}},
    {&Personality::safety, {-25, 0, 0, 0}},
    {&Personality::activity, {5, 25, 0, 0}},
    {&Personality::structure, {0, -25, 0, 10}},
    {&Personality::prevention, {-15, -10, 0, 10}},
    {&Personality::complexity, {5, 30, 0, -15}},
    {&Personality::sacrifices, {20, 5, 0, 0}},
    {&Personality::endgames, {0, -5, 0, 30}},
};
constexpr double OriginalityWeight = 20;
constexpr double RiskWeight = 12;

int personaAt(const Variation& variation, int match)
{
    if (variation.every > 0)
        return match / variation.every;
    const Chance chance(variation.seed);
    int persona = 0;
    for (int next = 0;; ++persona) {
        next += 1 + int(chance.uniform(persona) * LongestStay);
        if (match < next)
            return persona;
    }
}

Moods moodsAt(const Variation& variation, int engine, int match)
{
    const int persona = personaAt(variation, std::max(0, match - variation.since));
    const Chance chance = Chance(variation.seed).about(engine).about(persona);
    Moods moods;
    for (int i = 0; i < int(moods.size()); ++i)
        moods[i] = std::clamp(chance.normal(i), -Furthest, Furthest);
    return moods;
}
}

QString keyOf(std::string_view name)
{
    QString key = QString::fromLatin1(name.data(), qsizetype(name.size())).remove(u' ');
    key[0] = key[0].toLower();
    return key;
}

Persona varied(Persona persona, const Variation& variation, int engine, int match)
{
    const Chance chance = Chance(variation.seed).about(engine).about(Errors);
    persona.seed = quint32(chance.about(std::max(0, match - variation.since)).bits() >> 33) | 1;
    if (variation.amount <= 0)
        return persona;
    const Moods moods = moodsAt(variation, engine, match);
    const double amount = variation.amount / 100.;
    const auto shift = [amount](int& value, double by, int least) {
        value = std::clamp(value + int(std::lround(amount * by)), least, 100);
    };
    for (const auto& [trait, weights] : Influences) {
        double by = 0;
        for (size_t i = 0; i < moods.size(); ++i)
            by += weights[i] * moods[i];
        shift(persona.personality.*trait, std::clamp(by, -MostChange, MostChange), -100);
    }
    if (persona.personality.originality > 0)
        shift(persona.personality.originality, OriginalityWeight * moods[Original], 1);
    if (persona.habits != Humanization{})
        shift(persona.habits.risk, RiskWeight * moods[Bold], 0);
    return persona;
}

QStringList moodsOf(const Variation& variation, int engine, int match)
{
    if (variation.amount <= 0)
        return {};
    const auto word = [](const char* text) { return QCoreApplication::translate("Persona", text); };
    const Moods moods = moodsAt(variation, engine, match);
    std::array order{Bold, Sharp, Patient};
    std::ranges::stable_sort(order, std::greater(), [&](Mood mood) { return std::abs(moods[mood]); });
    QStringList result;
    for (const Mood mood : order) {
        if (std::abs(moods[mood]) < Noticeable || result.size() == MoodsNamed)
            break;
        const bool more = moods[mood] > 0;
        result << (mood == Bold    ? more ? word("bolder") : word("calmer")
                   : mood == Sharp ? more ? word("more tactical") : word("more positional")
                                   : more ? word("fonder of endgames") : word("fonder of the middlegame"));
    }
    return result;
}
