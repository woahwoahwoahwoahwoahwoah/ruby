#include "ConfigStore.h"
#include "EngineConfig.h"
#include <QDir>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {
constexpr qint64 LargestFile = 64 * 1024;

QDir folderOf(EngineKind engine)
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/configs/"_s + idOf(engine));
}

QString pathOf(EngineKind engine, const QString& name)
{
    return folderOf(engine).filePath(name + u".json"_s);
}

// Empty once the file is written.
QString write(const QString& path, const QByteArray& json)
{
    QSaveFile file(path);
    const bool written = file.open(QIODevice::WriteOnly) && file.write(json) == json.size() && file.commit();
    return written ? QString() : file.errorString();
}
}

ConfigStore::ConfigStore(Session* session, QObject* parent) : QObject(parent), m_session(session) {}

ConfigStore* ConfigStore::create(QQmlEngine* qml, QJSEngine*)
{
    return new ConfigStore(qml->singletonInstance<Session*>("Ruby", "Session"));
}

QStringList ConfigStore::saved(Advisor::Engine engine) const
{
    QStringList names = folderOf(EngineKind(engine)).entryList({u"*.json"_s}, QDir::Files, QDir::Name | QDir::IgnoreCase);
    for (QString& name : names)
        name.chop(5);
    return names;
}

bool ConfigStore::allows(const QString& name)
{
    static const QRegularExpression reserved(u"^(con|prn|aux|nul|com\\d|lpt\\d)(\\..*)?$"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression usable(u"^[^\\\\/:*?\"<>|\\x00-\\x1f]{1,60}$"_s);
    return usable.match(name).hasMatch() && !reserved.match(name).hasMatch() && name == name.trimmed() && !name.endsWith(u'.');
}

bool ConfigStore::save(Advisor::Engine engine, const QString& name, const QVariantMap& values)
{
    if (!allows(name))
        return false;
    const EngineKind kind = EngineKind(engine);
    folderOf(kind).mkpath(u"."_s);
    const QString fault = write(pathOf(kind, name), writeConfig(kind, values));
    tell(fault.isEmpty() ? tr("Configuration saved") : tr("The configuration was not saved"), name, fault);
    emit savedChanged();
    return fault.isEmpty();
}

QVariant ConfigStore::load(Advisor::Engine engine, const QString& name)
{
    return read(EngineKind(engine), pathOf(EngineKind(engine), name), tr("Configuration loaded"), tr("The configuration was not loaded"));
}

void ConfigStore::remove(Advisor::Engine engine, const QString& name)
{
    QFile file(pathOf(EngineKind(engine), name));
    const QString fault = file.moveToTrash() ? QString() : file.errorString();
    tell(fault.isEmpty() ? tr("Configuration moved to the recycle bin") : tr("The configuration was not removed"), name, fault);
    emit savedChanged();
}

void ConfigStore::exportTo(Advisor::Engine engine, const QUrl& file, const QVariantMap& values)
{
    const QString fault = write(file.toLocalFile(), writeConfig(EngineKind(engine), values));
    tell(fault.isEmpty() ? tr("Configuration exported") : tr("The configuration was not exported"), file.fileName(), fault);
}

QVariant ConfigStore::importFrom(Advisor::Engine engine, const QUrl& file)
{
    return read(EngineKind(engine), file.toLocalFile(), tr("Configuration imported"), tr("The configuration was not imported"));
}

QString ConfigStore::nameOf(const QUrl& file)
{
    return QFileInfo(file.toLocalFile()).completeBaseName();
}

QVariant ConfigStore::read(EngineKind engine, const QString& path, const QString& done, const QString& failed)
{
    const QString name = QFileInfo(path).completeBaseName();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        tell(failed, name, file.errorString());
        return {};
    }
    if (file.size() > LargestFile) {
        tell(failed, name, tr("The file is too large to be a configuration."));
        return {};
    }
    const EngineConfig config = readConfig(engine, file.readAll());
    tell(config.values ? done : failed, name, config.fault);
    return config.values ? QVariant(*config.values) : QVariant();
}

void ConfigStore::tell(const QString& title, const QString& name, const QString& fault)
{
    emit m_session->notice(fault.isEmpty() ? Session::Good : Session::Problem, title, fault.isEmpty() ? name : name + u": "_s + fault);
}
