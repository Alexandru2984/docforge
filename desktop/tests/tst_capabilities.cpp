#include <QtTest>

#include <QFileInfo>
#include <QStandardPaths>

#include "processing/Capabilities.h"

using namespace df;

class TestCapabilities : public QObject
{
    Q_OBJECT

private slots:
    void detectsKnownTools();
    void reportsAvailability();
    void probesVersions();
    void summarizesTools();
};

void TestCapabilities::detectsKnownTools()
{
    const Capabilities capabilities = Capabilities::detect();
    QVERIFY(!capabilities.all().isEmpty());
    QVERIFY(capabilities.find(QStringLiteral("qpdf")) != nullptr);
    QVERIFY(capabilities.find(QStringLiteral("pdftoppm")) != nullptr);
    QVERIFY(capabilities.find(QStringLiteral("missing-tool")) == nullptr);
    for (const Capability &capability : capabilities.all()) {
        QVERIFY(!capability.id.isEmpty());
        QVERIFY(!capability.name.isEmpty());
        if (capability.available)
            QVERIFY(QFileInfo::exists(capability.path));
    }
}

void TestCapabilities::reportsAvailability()
{
    const Capabilities capabilities = Capabilities::detect();
    QCOMPARE(capabilities.available(QStringLiteral("missing-tool")), false);
    QCOMPARE(capabilities.path(QStringLiteral("missing-tool")), QString());
    const Capability *qpdf = capabilities.find(QStringLiteral("qpdf"));
    QVERIFY(qpdf);
    QVERIFY(qpdf->required);
    QCOMPARE(capabilities.available(QStringLiteral("qpdf")),
             !capabilities.path(QStringLiteral("qpdf")).isEmpty());
}

void TestCapabilities::probesVersions()
{
    Capabilities capabilities = Capabilities::detect();
    if (!capabilities.available(QStringLiteral("qpdf")))
        QSKIP("qpdf is not installed");
    capabilities.probeVersions(2000);
    QVERIFY(!capabilities.version(QStringLiteral("qpdf")).isEmpty());
    QVERIFY(capabilities.version(QStringLiteral("qpdf")).contains(
        QStringLiteral("qpdf"), Qt::CaseInsensitive));
}

void TestCapabilities::summarizesTools()
{
    const Capabilities capabilities = Capabilities::detect();
    const QString summary = capabilities.summary();
    QVERIFY(summary.contains(QLatin1Char('/')));
    const QStringList parts =
        summary.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QCOMPARE(parts.size(), 2);
}

QTEST_GUILESS_MAIN(TestCapabilities)

#include "tst_capabilities.moc"
