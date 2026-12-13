#pragma once

#include <QDialog>
#include <QJsonObject>

#include "processing/InspectionService.h"

class QTreeWidget;
template <typename T>
class QFutureWatcher;

namespace df {

class TechnicalInspectorDialog : public QDialog
{
    Q_OBJECT

public:
    TechnicalInspectorDialog(const QString &source, QWidget *parent = nullptr);

    bool loaded() const { return m_loaded; }
    int topLevelCount() const;

private:
    void buildUi();
    void populate(const QJsonObject &inspection);

    QString m_source;
    QTreeWidget *m_tree{nullptr};
    QFutureWatcher<InspectionResult> *m_watcher{nullptr};
    bool m_loaded{false};
};

}  // namespace df
