#pragma once

#include <QFuture>
#include <QString>
#include <QStringList>

namespace df {

struct ReconstructionResult
{
    bool ok{false};
    QString html;
    int pages{0};
    int headings{0};
    int paragraphs{0};
    QStringList warnings;
    QString error;
};

class ReconstructionService
{
public:
    static ReconstructionResult reconstruct(const QString &path);
    static QFuture<ReconstructionResult> reconstructAsync(const QString &path);
};

}  // namespace df
