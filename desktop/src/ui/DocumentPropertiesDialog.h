#pragma once

#include <QDialog>

namespace df {

class PdfTab;

class DocumentPropertiesDialog : public QDialog
{
    Q_OBJECT

public:
    explicit DocumentPropertiesDialog(PdfTab *tab, QWidget *parent = nullptr);
};

}  // namespace df
