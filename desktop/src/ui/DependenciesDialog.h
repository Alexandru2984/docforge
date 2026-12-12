#pragma once

#include <QDialog>

#include "processing/Capabilities.h"

class QLabel;
class QTableWidget;

namespace df {

class DependenciesDialog : public QDialog
{
    Q_OBJECT

public:
    explicit DependenciesDialog(Capabilities capabilities,
                                QWidget *parent = nullptr);

private:
    void populate();
    void probe();

    Capabilities m_capabilities;
    QTableWidget *m_table{nullptr};
    QLabel *m_summary{nullptr};
};

}  // namespace df
