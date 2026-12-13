#pragma once

#include <QList>
#include <QString>

namespace df {

struct Capability
{
    QString id;
    QString name;
    QString purpose;
    QString path;
    QString version;
    QString installHint;
    bool available{false};
    bool required{false};
};

// Discovers optional local processing tools. Detection is cached; version
// probing is explicit so application startup stays fast.
class Capabilities
{
public:
    static Capabilities detect();

    const QList<Capability> &all() const { return m_tools; }
    bool available(const QString &id) const;
    QString path(const QString &id) const;
    QString version(const QString &id) const;
    Capability *find(const QString &id);
    const Capability *find(const QString &id) const;

    void probeVersions(int timeoutMs = 900);

    QString summary() const;
    static QString findVeraPdf();

private:
    QList<Capability> m_tools;
};

}  // namespace df
