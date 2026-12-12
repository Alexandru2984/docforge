#pragma once

#include <QWidget>

class QListWidget;
class QListWidgetItem;

namespace df {

class EditorDocument;

class EditorLayers : public QWidget
{
    Q_OBJECT

public:
    explicit EditorLayers(QWidget *parent = nullptr);

    void setDocument(EditorDocument *document);
    void refresh();

private:
    void rebuild();
    void selectCurrentItem();

    EditorDocument *m_document{nullptr};
    QListWidget *m_list{nullptr};
    bool m_updating{false};
};

}  // namespace df
