#pragma once

#include <QMarginsF>
#include <QPageLayout>
#include <QPageSize>
#include <QString>

class QPdfDocument;
class QPrinter;

namespace df {

struct PrintOptions
{
    QString pages{QStringLiteral("1-z")};
    QPageSize::PageSizeId paperSize{QPageSize::A4};
    QPageLayout::Orientation orientation{QPageLayout::Portrait};
    enum class Scale { Fit, Actual, Custom };
    Scale scale{Scale::Fit};
    double scalePercent{100.0};
    QMarginsF marginsMm{10, 10, 10, 10};
    int copies{1};
};

class PrintService
{
public:
    static bool printToPdf(QPdfDocument *document, const PrintOptions &options,
                           const QString &output, QString *error = nullptr);
    static bool paint(QPdfDocument *document, QPrinter *printer,
                      const PrintOptions &options, QString *error = nullptr);
    static void configurePrinter(QPrinter *printer, const PrintOptions &options);
};

}  // namespace df
