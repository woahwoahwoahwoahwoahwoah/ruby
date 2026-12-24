#pragma once
#include "Advisor.h"

// Keeps the user's configurations, a folder of JSON files for each engine, and passes them on as files.
// What is read comes back as the settings it holds, or as nothing, with a notice that says why.
class ConfigStore : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    explicit ConfigStore(Session* session, QObject* parent = nullptr);
    static ConfigStore* create(QQmlEngine* qml, QJSEngine* js);

    Q_INVOKABLE QStringList saved(Advisor::Engine engine) const;
    // Whether a configuration can go by this name, which is also that of its file.
    Q_INVOKABLE static bool allows(const QString& name);
    Q_INVOKABLE bool save(Advisor::Engine engine, const QString& name, const QVariantMap& values);
    Q_INVOKABLE QVariant load(Advisor::Engine engine, const QString& name);
    // Moves it to the recycle bin.
    Q_INVOKABLE void remove(Advisor::Engine engine, const QString& name);
    Q_INVOKABLE void exportTo(Advisor::Engine engine, const QUrl& file, const QVariantMap& values);
    Q_INVOKABLE QVariant importFrom(Advisor::Engine engine, const QUrl& file);
    Q_INVOKABLE static QString nameOf(const QUrl& file);

signals:
    void savedChanged();

private:
    QVariant read(EngineKind engine, const QString& path, const QString& done, const QString& failed);
    void tell(const QString& title, const QString& name, const QString& fault = {});

    Session* m_session;
};
