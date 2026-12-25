#pragma once
#include "Engines.h"
#include <optional>

struct EngineConfig {
    std::optional<QVariantMap> values;
    QString fault;
};

QString idOf(EngineKind engine);
QByteArray writeConfig(EngineKind engine, const QVariantMap& values);
EngineConfig readConfig(EngineKind engine, const QByteArray& json);
