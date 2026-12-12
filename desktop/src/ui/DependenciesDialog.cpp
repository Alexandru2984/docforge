#include "ui/DependenciesDialog.h"

#include "processing/HelperRuntime.h"

#include <QApplication>
#include <QBrush>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <utility>

namespace df {

DependenciesDialog::DependenciesDialog(Capabilities capabilities, QWidget *parent)
    : QDialog(parent), m_capabilities(std::move(capabilities))
{
    setWindowTitle(tr("Local document tools"));
    resize(860, 480);
    setSizeGripEnabled(true);

    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("DocForge uses local command-line tools for processing. qpdf is required; "
           "the other tools unlock optional features. No document is uploaded."),
        this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    m_summary = new QLabel(this);
    layout->addWidget(m_summary);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(5);
    m_table->setHorizontalHeaderLabels(
        {tr("Tool"), tr("Status"), tr("Version"), tr("Location"), tr("Used for")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    layout->addWidget(m_table, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    auto *refresh = buttons->addButton(tr("Check again"), QDialogButtonBox::ActionRole);
    connect(refresh, &QPushButton::clicked, this, &DependenciesDialog::probe);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    populate();
}

void DependenciesDialog::probe()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_capabilities.probeVersions(1500);
    QApplication::restoreOverrideCursor();
    populate();
}

void DependenciesDialog::populate()
{
    const QList<Capability> &tools = m_capabilities.all();
    const HelperRuntime &helper = HelperRuntime::instance();
    m_table->setRowCount(tools.size() + 1);
    int available = 0;
    for (int row = 0; row < tools.size(); ++row) {
        const Capability &tool = tools.at(row);
        if (tool.available)
            ++available;
        auto *name = new QTableWidgetItem(tool.name);
        name->setToolTip(tool.installHint);
        m_table->setItem(row, 0, name);

        QString status;
        if (tool.available)
            status = tr("Available");
        else if (tool.required)
            status = tr("Missing (required)");
        else
            status = tr("Missing (optional)");
        auto *statusItem = new QTableWidgetItem(status);
        if (tool.available)
            statusItem->setForeground(QBrush(QColor(0x2e, 0x7d, 0x32)));
        else if (tool.required)
            statusItem->setForeground(QBrush(QColor(0xc6, 0x28, 0x28)));
        else
            statusItem->setForeground(QBrush(QColor(0x8a, 0x6d, 0x1f)));
        m_table->setItem(row, 1, statusItem);

        m_table->setItem(row, 2,
                         new QTableWidgetItem(tool.version.isEmpty()
                                                  ? QStringLiteral("—")
                                                  : tool.version));
        m_table->setItem(row, 3,
                         new QTableWidgetItem(tool.available
                                                  ? tool.path
                                                  : tool.installHint));
        auto *purpose = new QTableWidgetItem(tool.purpose);
        purpose->setToolTip(tool.purpose);
        m_table->setItem(row, 4, purpose);
        m_table->resizeRowToContents(row);
    }
    const int helperRow = tools.size();
    m_table->setItem(helperRow, 0,
                     new QTableWidgetItem(tr("DocForge helper runtime")));
    auto *helperStatus = new QTableWidgetItem(
        helper.available() ? tr("Available") : tr("Missing (optional)"));
    helperStatus->setForeground(QBrush(
        helper.available() ? QColor(0x2e, 0x7d, 0x32) : QColor(0x8a, 0x6d, 0x1f)));
    m_table->setItem(helperRow, 1, helperStatus);
    m_table->setItem(helperRow, 2,
                     new QTableWidgetItem(helper.available()
                                              ? helper.pythonVersion()
                                              : QStringLiteral("—")));
    m_table->setItem(helperRow, 3,
                     new QTableWidgetItem(
                         helper.available()
                             ? helper.pythonPath()
                             : tr("Create desktop/.venv with pikepdf and reportlab")));
    m_table->setItem(helperRow, 4,
                     new QTableWidgetItem(
                         tr("Native text replacement, editor export, page "
                            "organizer and annotations")));
    m_table->resizeRowToContents(helperRow);
    if (helper.available())
        ++available;
    m_table->sortItems(0, Qt::AscendingOrder);
    m_summary->setText(
        tr("%1 of %2 tools available on this computer.")
            .arg(available)
            .arg(tools.size() + 1));
}

}  // namespace df
