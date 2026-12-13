#pragma once

#include <QDialog>
#include <QList>
#include <QString>

#include <functional>

class QLineEdit;
class QListWidget;

namespace df {

struct CommandPaletteItem
{
    QString title;
    QString subtitle;
    QString shortcut;
    bool enabled{true};
    std::function<void()> callback;
};

class CommandPaletteDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CommandPaletteDialog(const QList<CommandPaletteItem> &items,
                                  QWidget *parent = nullptr);

    int visibleCount() const;
    void setSearchText(const QString &text);
    bool triggerFirstVisible();

private:
    void filter();
    void triggerCurrent();

    QList<CommandPaletteItem> m_items;
    QLineEdit *m_search{nullptr};
    QListWidget *m_list{nullptr};
};

}  // namespace df
