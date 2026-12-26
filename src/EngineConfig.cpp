#include "EngineConfig.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {
constexpr auto Format = "ruby-engine-config"_L1;
constexpr int Version = 3;
constexpr EngineKind Kinds[] = {EngineKind::Ruby, EngineKind::Stockfish, EngineKind::Maia};

struct Field {
    enum Type { Flag, Whole, Real, Word, Place, Profiles, Ranges };

    QString name;
    Type type = Flag;
    double least = 0;
    double most = 0;
    QVariantList choices;
    bool orZero = false;
};

QString tr(const char* text)
{
    return QCoreApplication::translate("EngineConfig", text);
}

QList<Field> fieldsOf(EngineKind engine)
{
    static const QVariantList styles{u"off"_s, u"solid"_s, u"balanced"_s, u"aggressive"_s, u"tactical"_s, u"positional"_s, u"defensive"_s,
                                     u"creative"_s, u"universal"_s, u"endgame"_s, u"attacking"_s, u"counterattacking"_s, u"practical"_s};
    static const QVariantList protections{u"off"_s, u"basic"_s, u"strong"_s, u"full"_s};
    const EngineTraits traits = traitsOf(engine);
    QList<Field> fields{
        {.name = u"rating"_s, .type = Field::Whole, .least = double(traits.lowestRating), .most = double(traits.highestRating), .orZero = true},
        {.name = u"style"_s, .type = Field::Place, .choices = styles},
        {.name = u"profiles"_s, .type = Field::Profiles, .choices = styles},
        {.name = u"humanization"_s, .type = Field::Place,
         .choices = {u"off"_s, u"minimal"_s, u"subtle"_s, u"natural"_s, u"moderate"_s, u"strong"_s, u"custom"_s}},
        {.name = u"variation"_s, .type = Field::Place, .choices = {u"off"_s, u"low"_s, u"moderate"_s, u"high"_s, u"custom"_s}},
        {.name = u"variationAmount"_s, .type = Field::Whole, .least = 5, .most = 100},
        {.name = u"variationEvery"_s, .type = Field::Whole, .choices = {0, 1, 2, 3, 5}},
        {.name = u"seed"_s, .type = Field::Whole, .least = 1, .most = 999999},
        {.name = u"countdown"_s},
        {.name = u"countdownDisplay"_s, .type = Field::Place, .choices = {u"delayed"_s, u"immediate"_s}},
        {.name = u"automaticDelay"_s},
        {.name = u"pace"_s, .type = Field::Place, .choices = {u"instant"_s, u"fast"_s, u"natural"_s, u"deliberate"_s, u"slow"_s}},
        {.name = u"delay"_s, .type = Field::Whole, .least = 1, .most = 60},
        {.name = u"shortestDelay"_s, .type = Field::Whole, .most = 60},
        {.name = u"longestDelay"_s, .type = Field::Whole, .least = 1, .most = 60},
        {.name = u"explainable"_s},
        {.name = u"simpleWins"_s},
        {.name = u"varied"_s},
        {.name = u"variety"_s, .type = Field::Whole, .least = 10, .most = 100},
        {.name = u"threads"_s, .type = Field::Whole, .most = 1024},
        {.name = u"floating"_s},
        {.name = u"floatingMode"_s, .type = Field::Place, .choices = {u"depth"_s, u"rating"_s}},
        {.name = u"depthRanges"_s, .type = Field::Ranges, .least = double(traits.leastDepth), .most = double(traits.greatestDepth)},
        {.name = u"ratingRanges"_s, .type = Field::Ranges, .least = double(traits.lowestRating), .most = double(traits.highestRating)},
        {.name = u"liveHumanization"_s, .type = Field::Place, .choices = {u"off"_s, u"instant"_s, u"fluid"_s}},
        {.name = u"mistakeChance"_s, .type = Field::Whole, .most = 100},
        {.name = u"inaccuracyFrequency"_s, .type = Field::Whole, .most = 100},
        {.name = u"blunderChance"_s, .type = Field::Whole, .most = 100},
        {.name = u"mistakeSeverity"_s, .type = Field::Place,
         .choices = {u"verySubtle"_s, u"mild"_s, u"moderate"_s, u"significant"_s, u"severe"_s, u"custom"_s}},
        {.name = u"leastMistake"_s, .type = Field::Whole, .least = 10, .most = 1000},
        {.name = u"greatestMistake"_s, .type = Field::Whole, .least = 10, .most = 1000},
        {.name = u"maximumLoss"_s, .type = Field::Whole, .least = 50, .most = 1000, .orZero = true},
        {.name = u"mistakeProtection"_s, .type = Field::Place, .choices = protections},
        {.name = u"fluidity"_s, .type = Field::Place, .choices = {u"light"_s, u"balanced"_s, u"pronounced"_s, u"custom"_s}},
        {.name = u"fluidIntensity"_s, .type = Field::Whole, .least = 1, .most = 100},
        {.name = u"fluidAdaptation"_s, .type = Field::Whole, .most = 100},
        {.name = u"fluidComplexity"_s, .type = Field::Whole, .most = 100},
        {.name = u"fluidProtection"_s, .type = Field::Place, .choices = protections},
        {.name = u"fluidMildest"_s, .type = Field::Whole, .least = 10, .most = 1000},
        {.name = u"fluidGravest"_s, .type = Field::Whole, .least = 10, .most = 1000},
        {.name = u"fluidLeastChance"_s, .type = Field::Whole, .most = 100},
        {.name = u"fluidGreatestChance"_s, .type = Field::Whole, .most = 100}};
    for (const ruby::Habit& habit : ruby::Habits)
        if (engine != EngineKind::Maia || habit.value != &ruby::Humanization::timeVariation)
            fields << Field{.name = keyOf(habit.name), .type = Field::Whole, .most = double(habit.most)};
    if (engine == EngineKind::Maia)
        return fields << Field{.name = u"model"_s, .type = Field::Word, .choices = {u"5M"_s, u"23M"_s, u"79M"_s}}
                      << Field{.name = u"device"_s, .type = Field::Word, .choices = {u"Auto"_s, u"CPU"_s, u"GPU"_s}}
                      << Field{.name = u"opponent"_s, .type = Field::Whole, .least = double(traits.lowestRating),
                               .most = double(traits.highestRating), .orZero = true}
                      << Field{.name = u"temperature"_s, .type = Field::Real, .most = 1.5}
                      << Field{.name = u"topShare"_s, .type = Field::Real, .least = 0.5, .most = 1}
                      << Field{.name = u"history"_s};
    fields << Field{.name = u"vision"_s, .type = Field::Whole, .most = double(traits.farthestVision)}
           << Field{.name = u"seconds"_s, .type = Field::Whole, .choices = {0, 1, 2, 3, 5, 10, 15, 20, 30, 60}}
           << Field{.name = u"depth"_s, .type = Field::Whole, .most = 40}
           << Field{.name = u"hash"_s, .type = Field::Whole, .choices = {0, 16, 32, 64, 128, 256, 512, 1024}};
    if (engine == EngineKind::Stockfish)
        fields << Field{.name = u"skill"_s, .type = Field::Whole, .most = 20};
    return fields;
}

std::optional<QVariant> profilesFrom(const QJsonValue& value, const QVariantList& styles)
{
    if (!value.isObject())
        return {};
    QVariantMap profiles;
    const QJsonObject changed = value.toObject();
    for (auto style = changed.begin(); style != changed.end(); ++style) {
        const qsizetype place = styles.indexOf(QVariant(style.key()));
        if (place <= int(ruby::Style::None) || !style->isObject())
            return {};
        QVariantMap parts;
        const QJsonObject changes = style->toObject();
        for (auto part = changes.begin(); part != changes.end(); ++part) {
            const auto trait = std::ranges::find(ruby::Traits, part.key(), [](const ruby::Trait& known) { return keyOf(known.name); });
            const double number = part->toDouble(NAN);
            if (trait == ruby::Traits.end() || !(number >= trait->least && number <= 100) || number != std::floor(number))
                return {};
            parts[part.key()] = int(number);
        }
        profiles[QString::number(place)] = parts;
    }
    return profiles;
}

QJsonObject writtenProfiles(const QVariantMap& profiles, const QVariantList& styles)
{
    QJsonObject written;
    for (auto style = profiles.begin(); style != profiles.end(); ++style)
        if (const QVariantMap parts = style->toMap(); !parts.isEmpty())
            written[styles.value(style.key().toInt()).toString()] = QJsonObject::fromVariantMap(parts);
    return written;
}

std::optional<QVariant> rangesFrom(const QJsonValue& value, const Field& field)
{
    if (!value.isArray())
        return {};
    QVariantList rows;
    for (const QJsonValue& entry : value.toArray()) {
        const QJsonObject row = entry.toObject();
        if (row.size() != 2 || !row[u"moves"_s].isString())
            return {};
        rows << QVariantMap{{"moves", row[u"moves"_s].toString()}, {"value", row[u"value"_s].toInt(int(field.least) - 1)}};
    }
    const bool valid = strengthTable(rows, int(field.least), int(field.most)).ranges().size() == rows.size();
    return valid ? std::optional<QVariant>(rows) : std::nullopt;
}

QJsonArray writtenRanges(const QVariantList& rows, const Field& field)
{
    QJsonArray written;
    for (const StrengthRange& range : strengthTable(rows, int(field.least), int(field.most)).ranges())
        written << QJsonObject{{"moves"_L1, range.moves()}, {"value"_L1, range.value}};
    return written;
}

QString wanted(const Field& field)
{
    if (field.type == Field::Flag)
        return tr("“%1” must be true or false.").arg(field.name);
    if (field.type == Field::Profiles)
        return tr("“%1” must name styles with the parts changed in them, like {\"solid\": {\"kingSafety\": 80}}.").arg(field.name);
    if (field.type == Field::Ranges)
        return tr("“%1” must list moves with a whole number from %2 to %3, like [{\"moves\": \"1-5\", \"value\": %3}].")
            .arg(field.name).arg(field.least).arg(field.most);
    if (!field.choices.isEmpty()) {
        QStringList choices;
        for (const QVariant& choice : field.choices)
            choices << choice.toString();
        return tr("“%1” must be one of these: %2.").arg(field.name, choices.join(u", "_s));
    }
    return (field.type == Field::Real ? tr("“%1” must be a number from %2 to %3.")
            : field.orZero            ? tr("“%1” must be a whole number from %2 to %3, or 0.")
                                      : tr("“%1” must be a whole number from %2 to %3.")).arg(field.name).arg(field.least).arg(field.most);
}

std::optional<QVariant> valueOf(const Field& field, const QJsonValue& value)
{
    switch (field.type) {
    case Field::Flag:
        return value.isBool() ? std::optional<QVariant>(value.toBool()) : std::nullopt;
    case Field::Word:
    case Field::Place: {
        const qsizetype place = value.isString() ? field.choices.indexOf(QVariant(value.toString())) : -1;
        if (place < 0)
            return {};
        return field.type == Field::Word ? field.choices[place] : QVariant(int(place));
    }
    case Field::Profiles:
        return profilesFrom(value, field.choices);
    case Field::Ranges:
        return rangesFrom(value, field);
    case Field::Whole:
    case Field::Real:
        break;
    }
    if (!value.isDouble())
        return {};
    const double number = value.toDouble();
    if (field.type == Field::Real)
        return number >= field.least && number <= field.most ? std::optional<QVariant>(number) : std::nullopt;
    const bool known = !field.choices.isEmpty() ? std::ranges::any_of(field.choices, [&](const QVariant& choice) { return choice.toInt() == number; })
                                                : (number >= field.least && number <= field.most) || (field.orZero && number == 0);
    return known && number == std::floor(number) ? std::optional<QVariant>(int(number)) : std::nullopt;
}

QString problem(EngineKind engine, const QJsonObject& root)
{
    if (root["format"_L1].toString() != Format)
        return tr("This is not an engine configuration of Ruby.");
    const QString id = root["engine"_L1].toString();
    if (id != idOf(engine)) {
        const auto other = std::ranges::find(Kinds, id, idOf);
        return other == std::end(Kinds) ? tr("It is for an engine Ruby does not know.")
                                        : tr("It is for %1 and cannot be used for %2.").arg(traitsOf(*other).name, traitsOf(engine).name);
    }
    if (root["version"_L1].toInt() > Version)
        return tr("It was made by a newer version of Ruby.");
    if (root["version"_L1].toInt() < 1 || !root["settings"_L1].isObject())
        return tr("It is incomplete.");
    return {};
}
}

QString idOf(EngineKind engine)
{
    switch (engine) {
    case EngineKind::Stockfish: return u"stockfish-19"_s;
    case EngineKind::Maia: return u"maia-3"_s;
    case EngineKind::Ruby: break;
    }
    return u"ruby"_s;
}

QByteArray writeConfig(EngineKind engine, const QVariantMap& values)
{
    QJsonObject settings;
    for (const Field& field : fieldsOf(engine)) {
        const QVariant value = values.value(field.name);
        switch (field.type) {
        case Field::Flag: settings[field.name] = value.toBool(); break;
        case Field::Whole: settings[field.name] = value.toInt(); break;
        case Field::Real: settings[field.name] = value.toDouble(); break;
        case Field::Word: settings[field.name] = value.toString(); break;
        case Field::Place: settings[field.name] = field.choices.value(value.toInt()).toString(); break;
        case Field::Profiles: settings[field.name] = writtenProfiles(value.toMap(), field.choices); break;
        case Field::Ranges: settings[field.name] = writtenRanges(value.toList(), field); break;
        }
    }
    return QJsonDocument(QJsonObject{{"format"_L1, Format}, {"version"_L1, Version}, {"engine"_L1, idOf(engine)}, {"settings"_L1, settings}})
        .toJson();
}

EngineConfig readConfig(EngineKind engine, const QByteArray& json)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError)
        return {{}, tr("It is not valid JSON. Line %1: %2.").arg(json.first(std::min<qsizetype>(error.offset, json.size())).count('\n') + 1)
                                                            .arg(error.errorString())};
    const QJsonObject root = document.object();
    if (const QString fault = problem(engine, root); !fault.isEmpty())
        return {{}, fault};

    const QList<Field> fields = fieldsOf(engine);
    const QJsonObject settings = root["settings"_L1].toObject();
    QVariantMap values;
    for (auto entry = settings.begin(); entry != settings.end(); ++entry) {
        const auto field = std::ranges::find(fields, entry.key(), &Field::name);
        if (field == fields.end())
            return {{}, tr("%1 has no setting “%2”.").arg(traitsOf(engine).name, entry.key())};
        const auto value = valueOf(*field, entry.value());
        if (!value)
            return {{}, wanted(*field)};
        values[field->name] = *value;
    }
    if (values.contains(u"threads"_s))
        values[u"threads"_s] = std::min(values[u"threads"_s].toInt(), processors());
    return {values, {}};
}
