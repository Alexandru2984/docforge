#include <QtTest>

#include "core/PagePlan.h"

using namespace df;

class TestPagePlan : public QObject
{
    Q_OBJECT

private slots:
    void parsesOrderedPlan();
    void allowsBlankPages();
    void appliesUniformCrop();
    void normalizesRotation();
    void rejectsInvalidPlans();
    void serializesRoundTrip();
};

void TestPagePlan::parsesOrderedPlan()
{
    const QJsonArray pages = QJsonArray{
        QJsonObject{{QStringLiteral("input"), 1}, {QStringLiteral("source"), 2}},
        QJsonObject{{QStringLiteral("input"), 2}, {QStringLiteral("source"), 1}},
        QJsonObject{{QStringLiteral("input"), 1}, {QStringLiteral("source"), 2}},
    };
    const QList<PagePlanEntry> plan = parsePagePlan(pages, {3, 4});
    QCOMPARE(plan.size(), 3);
    QCOMPARE(plan.at(0).input, 1);
    QCOMPARE(plan.at(0).source, 2);
    QCOMPARE(plan.at(1).input, 2);
    QCOMPARE(plan.at(2).source, 2);
}

void TestPagePlan::allowsBlankPages()
{
    const QJsonArray pages = QJsonArray{
        QJsonObject{{QStringLiteral("blank"), true},
                    {QStringLiteral("width_mm"), 210},
                    {QStringLiteral("height_mm"), 297}},
    };
    const QList<PagePlanEntry> plan = parsePagePlan(pages, {1});
    QCOMPARE(plan.size(), 1);
    QVERIFY(plan.at(0).blank);
    QCOMPARE(plan.at(0).blankWidthMm, 210.0);
    QCOMPARE(plan.at(0).blankHeightMm, 297.0);
}

void TestPagePlan::appliesUniformCrop()
{
    const QJsonArray pages = QJsonArray{
        QJsonObject{{QStringLiteral("input"), 1},
                    {QStringLiteral("source"), 1},
                    {QStringLiteral("crop_mm"), 12.5}},
    };
    const QList<PagePlanEntry> plan = parsePagePlan(pages, {1});
    QCOMPARE(plan.at(0).cropLeftMm, 12.5);
    QCOMPARE(plan.at(0).cropBottomMm, 12.5);
    QCOMPARE(plan.at(0).cropRightMm, 12.5);
    QCOMPARE(plan.at(0).cropTopMm, 12.5);
}

void TestPagePlan::normalizesRotation()
{
    const QJsonArray pages = QJsonArray{
        QJsonObject{{QStringLiteral("input"), 1},
                    {QStringLiteral("source"), 1},
                    {QStringLiteral("rotate"), -90}},
    };
    const QList<PagePlanEntry> plan = parsePagePlan(pages, {1});
    QCOMPARE(plan.at(0).rotate, 270);
}

void TestPagePlan::rejectsInvalidPlans()
{
    QVERIFY_EXCEPTION_THROWN(parsePagePlan(QJsonArray(), {1}), PagePlanError);
    QVERIFY_EXCEPTION_THROWN(parsePagePlan(QJsonArray{QJsonObject{}}, {}),
                             PagePlanError);
    QVERIFY_EXCEPTION_THROWN(
        parsePagePlan(QJsonArray{QJsonObject{{QStringLiteral("input"), 2},
                                             {QStringLiteral("source"), 1}}},
                      {1}),
        PagePlanError);
    QVERIFY_EXCEPTION_THROWN(
        parsePagePlan(QJsonArray{QJsonObject{{QStringLiteral("input"), 1},
                                             {QStringLiteral("source"), 9}}},
                      {1}),
        PagePlanError);
    QVERIFY_EXCEPTION_THROWN(
        parsePagePlan(QJsonArray{QJsonObject{{QStringLiteral("blank"), true},
                                             {QStringLiteral("source"), 1}}},
                      {1}),
        PagePlanError);
    QVERIFY_EXCEPTION_THROWN(
        parsePagePlan(QJsonArray{QJsonObject{{QStringLiteral("input"), 1},
                                             {QStringLiteral("source"), 1},
                                             {QStringLiteral("rotate"), 45}}},
                      {1}),
        PagePlanError);
}

void TestPagePlan::serializesRoundTrip()
{
    const QJsonArray pages = QJsonArray{
        QJsonObject{{QStringLiteral("input"), 1},
                    {QStringLiteral("source"), 2},
                    {QStringLiteral("rotate"), 90},
                    {QStringLiteral("crop_left_mm"), 5.0}},
        QJsonObject{{QStringLiteral("blank"), true},
                    {QStringLiteral("width_mm"), 100},
                    {QStringLiteral("height_mm"), 200}},
    };
    const QList<PagePlanEntry> plan = parsePagePlan(pages, {2});
    const QJsonArray serialized = serializePagePlan(plan);
    QCOMPARE(serialized.size(), 2);
    QCOMPARE(serialized.at(0).toObject().value(QStringLiteral("source")).toInt(), 2);
    QCOMPARE(serialized.at(1).toObject().value(QStringLiteral("blank")).toBool(), true);
}

QTEST_GUILESS_MAIN(TestPagePlan)

#include "tst_pageplan.moc"
