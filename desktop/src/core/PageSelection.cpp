#include "core/PageSelection.h"

#include <QRegularExpression>
#include <QStringList>

namespace df {
namespace {

int parseBound(const QString &value, int pageCount, const QString &original)
{
    if (value == QLatin1String("z"))
        return pageCount;
    bool ok = false;
    const int number = value.toInt(&ok);
    if (!ok || number < 1 || number > pageCount)
        throw PageSelectionError(
            QStringLiteral("Page selection '%1' is outside the document").arg(original));
    return number;
}

}  // namespace

QList<int> parsePageSelection(const QString &spec, int pageCount, int maxPages)
{
    if (pageCount <= 0)
        throw PageSelectionError(QStringLiteral("The document has no pages"));
    const QString normalized = spec.trimmed().toLower();
    if (normalized.isEmpty())
        throw PageSelectionError(QStringLiteral("Page selection is empty"));
    if (normalized == QLatin1String("all") || normalized == QLatin1String("1-z")) {
        QList<int> pages;
        pages.reserve(pageCount);
        for (int page = 1; page <= pageCount; ++page)
            pages.append(page);
        return pages;
    }

    QList<int> pages;
    const QStringList tokens = normalized.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &raw : tokens) {
        const QString token = raw.trimmed();
        if (token.isEmpty())
            continue;
        const int dash = token.indexOf(QLatin1Char('-'));
        if (dash < 0) {
            pages.append(parseBound(token, pageCount, normalized));
        } else {
            const QString firstText = token.left(dash).trimmed();
            const QString lastText = token.mid(dash + 1).trimmed();
            if (firstText.isEmpty() || lastText.isEmpty())
                throw PageSelectionError(
                    QStringLiteral("Page range '%1' is incomplete").arg(token));
            const int first = parseBound(firstText, pageCount, normalized);
            const int last = parseBound(lastText, pageCount, normalized);
            if (first > last)
                throw PageSelectionError(
                    QStringLiteral("Page range '%1' is reversed").arg(token));
            for (int page = first; page <= last; ++page)
                pages.append(page);
        }
        if (pages.size() > maxPages)
            throw PageSelectionError(QStringLiteral("Page selection is too large"));
    }
    if (pages.isEmpty())
        throw PageSelectionError(QStringLiteral("Page selection is empty"));
    return pages;
}

QString rangeSpec(const QList<int> &pages)
{
    if (pages.isEmpty())
        return QString();
    QStringList parts;
    int start = pages.front();
    int previous = start;
    for (qsizetype index = 1; index <= pages.size(); ++index) {
        const int current = index < pages.size() ? pages.at(index) : -1;
        if (current == previous + 1) {
            previous = current;
            continue;
        }
        if (start == previous)
            parts.append(QString::number(start));
        else
            parts.append(QStringLiteral("%1-%2").arg(start).arg(previous));
        if (current >= 0) {
            start = current;
            previous = current;
        }
    }
    return parts.join(QLatin1Char(','));
}

int normalizeRotation(int angle)
{
    if (angle % 90 != 0)
        throw PageSelectionError(QStringLiteral("Rotation must be a multiple of 90 degrees"));
    int normalized = angle % 360;
    if (normalized < 0)
        normalized += 360;
    return normalized;
}

}  // namespace df
