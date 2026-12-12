#pragma once

#include <QList>
#include <QString>

#include <stdexcept>

namespace df {

class PageSelectionError : public std::runtime_error
{
public:
    explicit PageSelectionError(const QString &message)
        : std::runtime_error(message.toStdString()), m_message(message)
    {
    }
    const QString &message() const { return m_message; }

private:
    QString m_message;
};

// Parses "1-3,7,9-z", "all" or "1-z" into explicit 1-based page numbers.
// Duplicates are preserved; the caller decides whether they are meaningful.
QList<int> parsePageSelection(const QString &spec, int pageCount,
                              int maxPages = 5000);

// Compacts an ordered page list into a qpdf page range specification.
QString rangeSpec(const QList<int> &pages);

// Normalizes -270..270 to 0/90/180/270; rejects other values.
int normalizeRotation(int angle);

}  // namespace df
