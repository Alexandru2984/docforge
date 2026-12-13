#pragma once

#include <QObject>
#include <QString>

#include <memory>

#include "app/Theme.h"

class QApplication;
class QLockFile;
class QTranslator;

namespace df {

class Database;

class Application : public QObject
{
    Q_OBJECT

public:
    explicit Application(QApplication &application, QObject *parent = nullptr);
    ~Application() override;

    bool initialize(QString *error = nullptr);
    QString startupWarning() const { return m_startupWarning; }

    Database *database() const { return m_database; }

    ThemeMode theme() const;
    void setTheme(ThemeMode mode);

    // "system", "en" or "ro".
    QString language() const;
    void setLanguage(const QString &language);

    static QString version();

signals:
    void themeChanged();
    void languageChanged();

private:
    void applyTheme();
    void installTranslators();
    QString effectiveLanguage() const;

    QApplication &m_application;
    std::unique_ptr<QLockFile> m_profileLock;
    Database *m_database{nullptr};
    QTranslator *m_translator{nullptr};
    QString m_startupWarning;
    QString m_language{QStringLiteral("system")};
    ThemeMode m_theme{ThemeMode::System};
};

}  // namespace df
