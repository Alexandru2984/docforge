#include <QtTest>

#include "core/PageSelection.h"

using namespace df;

class TestPageSelection : public QObject
{
    Q_OBJECT

private slots:
    void parsesSimpleRanges();
    void parsesOpenEndedRanges();
    void parsesDocumentLimit();
    void preservesDuplicates();
    void rejectsInvalidSelections();
    void rejectsReverseRanges();
    void compactsRanges();
    void normalizesRotation();
};

void TestPageSelection::parsesSimpleRanges()
{
    QCOMPARE(parsePageSelection(QStringLiteral("1-3,7"), 10),
             (QList<int>{1, 2, 3, 7}));
    QCOMPARE(parsePageSelection(QStringLiteral(" 2 , 4-5 "), 5),
             (QList<int>{2, 4, 5}));
}

void TestPageSelection::parsesOpenEndedRanges()
{
    QCOMPARE(parsePageSelection(QStringLiteral("5-z"), 7),
             (QList<int>{5, 6, 7}));
    QCOMPARE(parsePageSelection(QStringLiteral("1-z"), 4),
             (QList<int>{1, 2, 3, 4}));
    QCOMPARE(parsePageSelection(QStringLiteral("all"), 3),
             (QList<int>{1, 2, 3}));
}

void TestPageSelection::parsesDocumentLimit()
{
    QCOMPARE(parsePageSelection(QStringLiteral("1-z"), 250).size(), 250);
}

void TestPageSelection::preservesDuplicates()
{
    QCOMPARE(parsePageSelection(QStringLiteral("2,2,1"), 3),
             (QList<int>{2, 2, 1}));
}

void TestPageSelection::rejectsInvalidSelections()
{
    QVERIFY_EXCEPTION_THROWN(parsePageSelection(QString(), 3), PageSelectionError);
    QVERIFY_EXCEPTION_THROWN(parsePageSelection(QStringLiteral("abc"), 3),
                             PageSelectionError);
    QVERIFY_EXCEPTION_THROWN(parsePageSelection(QStringLiteral("0"), 3),
                             PageSelectionError);
    QVERIFY_EXCEPTION_THROWN(parsePageSelection(QStringLiteral("4"), 3),
                             PageSelectionError);
    QVERIFY_EXCEPTION_THROWN(parsePageSelection(QStringLiteral("1-"), 3),
                             PageSelectionError);
    QVERIFY_EXCEPTION_THROWN(parsePageSelection(QStringLiteral("all"), 0),
                             PageSelectionError);
}

void TestPageSelection::rejectsReverseRanges()
{
    QVERIFY_EXCEPTION_THROWN(parsePageSelection(QStringLiteral("4-2"), 5),
                             PageSelectionError);
}

void TestPageSelection::compactsRanges()
{
    QCOMPARE(rangeSpec({1, 2, 3, 5, 7, 8}), QStringLiteral("1-3,5,7-8"));
    QCOMPARE(rangeSpec({4}), QStringLiteral("4"));
    QCOMPARE(rangeSpec({}), QString());
    QCOMPARE(rangeSpec({3, 1, 2}), QStringLiteral("3,1-2"));
}

void TestPageSelection::normalizesRotation()
{
    QCOMPARE(normalizeRotation(90), 90);
    QCOMPARE(normalizeRotation(-90), 270);
    QCOMPARE(normalizeRotation(450), 90);
    QCOMPARE(normalizeRotation(-360), 0);
    QVERIFY_EXCEPTION_THROWN(normalizeRotation(45), PageSelectionError);
}

QTEST_GUILESS_MAIN(TestPageSelection)

#include "tst_pageselection.moc"
