#pragma once

#include <QImage>
#include <QList>
#include <QMarginsF>
#include <QRectF>
#include <QSizeF>
#include <QString>

class QTextDocument;

namespace df {

struct FlowSettings
{
    QSizeF pageSizePt{595, 842};
    QMarginsF marginsPt{56, 56, 56, 56};  // 20 mm
    qreal headerSpacingPt{8};
    qreal footerSpacingPt{8};
    qreal headerFontSizePt{8};
    qreal footerFontSizePt{8};
    QString headerLeft;
    QString headerCenter;
    QString headerRight;
    QString footerLeft;
    QString footerCenter;
    QString footerRight;
    bool skipFirstPageHeaderFooter{false};
    int startPageNumber{1};
};

// Flow-document pagination and PDF publication. The document itself is the
// source of truth; viewport zoom and screen size never affect the geometry.
class FlowDocument
{
public:
    static qreal headerBand(const FlowSettings &settings);
    static qreal footerBand(const FlowSettings &settings);
    static QRectF contentRect(const FlowSettings &settings);
    static void applyPageSize(QTextDocument &document,
                              const FlowSettings &settings);
    static int pageCount(QTextDocument &document, const FlowSettings &settings);
    static bool exportPdf(QTextDocument &document, const FlowSettings &settings,
                          const QString &path, QString *error = nullptr);
    static QList<QImage> renderPages(QTextDocument &document,
                                     const FlowSettings &settings, qreal scale,
                                     QString *error = nullptr);
    static QString expandPlaceholders(const QString &text, int pageNumber,
                                      int totalPages);
};

}  // namespace df
