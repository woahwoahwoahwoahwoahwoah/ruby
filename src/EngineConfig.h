#pragma once
#include "Engines.h"
#include <optional>

// The settings of one engine as a JSON file. A file names its engine and is good for no other.
struct EngineConfig {
    // What the file sets, under the names the settings have in the app. None if there is something wrong with it.
    std::optional<QVariantMap> values;
    QString fault;
};

// Names the engine in files and folders.
QString idOf(EngineKind engine);
QByteArray writeConfig(EngineKind engine, const QVariantMap& values);
EngineConfig readConfig(EngineKind engine, const QByteArray& json);
