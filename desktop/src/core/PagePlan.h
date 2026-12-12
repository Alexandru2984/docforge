#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>

#include <stdexcept>

namespace df {

struct PagePlanEntry
{
    // 1-based source document. Zero only for a blank page.
    int input{1};
    int source{0};
    bool blank{false};
    int rotate{0};
    double cropLeftMm{0};
    double cropBottomMm{0};
    double cropRightMm{0};
    double cropTopMm{0};
    double blankWidthMm{0};
    double blankHeightMm{0};
};

class PagePlanError : public std::runtime_error
{
public:
    explicit PagePlanError(const QString &message)
        : std::runtime_error(message.toStdString()), m_message(message)
    {
    }
    const QString &message() const { return m_message; }

private:
    QString m_message;
};

// Validates the declarative organizer plan used by the web implementation.
// The plan is ordered: repeated pages duplicate, omitted pages delete and blank
// entries insert pages. Cropping changes only the visible page area.
QList<PagePlanEntry> parsePagePlan(const QJsonArray &pages,
                                   const QList<int> &pageCounts,
                                   int maxPages = 500);

QJsonArray serializePagePlan(const QList<PagePlanEntry> &plan);

}  // namespace df
