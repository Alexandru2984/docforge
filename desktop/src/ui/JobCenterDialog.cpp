#include "ui/JobCenterDialog.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

#include "processing/JobManager.h"

namespace df {
namespace {

QColor stateColor(JobState state)
{
    switch (state) {
    case JobState::Succeeded:
        return QColor(0x2e, 0x7d, 0x32);
    case JobState::Failed:
        return QColor(0xc6, 0x28, 0x28);
    case JobState::Canceled:
        return QColor(0x75, 0x75, 0x75);
    case JobState::Running:
        return QColor(0x15, 0x65, 0xc0);
    case JobState::Queued:
    default:
        return QColor(0x55, 0x55, 0x55);
    }
}

}  // namespace

JobCenterDialog::JobCenterDialog(JobManager *manager, QWidget *parent)
    : QDialog(parent), m_manager(manager)
{
    setWindowTitle(tr("Job center"));
    resize(860, 420);
    setSizeGripEnabled(true);

    auto *layout = new QVBoxLayout(this);
    auto *hint = new QLabel(
        tr("Processing runs in the background. Source documents are never modified; "
           "each job publishes validated output files."),
        this);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(6);
    m_table->setHorizontalHeaderLabels({tr("Operation"), tr("Status"), tr("Progress"),
                                        tr("Inputs"), tr("Output folder"),
                                        tr("Started")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_table->verticalHeader()->hide();
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    layout->addWidget(m_table, 1);

    auto *buttons = new QHBoxLayout;
    m_cancelButton = new QPushButton(tr("Cancel job"), this);
    m_openButton = new QPushButton(tr("Open output"), this);
    m_folderButton = new QPushButton(tr("Open output folder"), this);
    auto *close = new QPushButton(tr("Close"), this);
    buttons->addWidget(m_cancelButton);
    buttons->addWidget(m_openButton);
    buttons->addWidget(m_folderButton);
    buttons->addStretch();
    buttons->addWidget(close);
    layout->addLayout(buttons);

    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_cancelButton, &QPushButton::clicked, this, [this] {
        const quint64 id = selectedJobId();
        if (id != 0 && m_manager)
            m_manager->cancel(id);
    });
    connect(m_openButton, &QPushButton::clicked, this, [this] {
        const quint64 id = selectedJobId();
        if (id == 0 || !m_manager)
            return;
        const JobInfo info = m_manager->job(id);
        QStringList pdfOutputs;
        for (const QString &output : info.outputs) {
            if (output.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
                pdfOutputs.append(output);
            else
                QDesktopServices::openUrl(QUrl::fromLocalFile(output));
        }
        for (const QString &output : pdfOutputs)
            emit openOutputRequested(output);
    });
    connect(m_folderButton, &QPushButton::clicked, this, [this] {
        const quint64 id = selectedJobId();
        if (id == 0 || !m_manager)
            return;
        const JobInfo info = m_manager->job(id);
        const QString folder = !info.outputs.isEmpty()
                                   ? QFileInfo(info.outputs.front()).absolutePath()
                                   : info.outputDir;
        if (!folder.isEmpty())
            QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this,
            &JobCenterDialog::updateButtons);

    if (m_manager) {
        connect(m_manager, &JobManager::jobAdded, this,
                [this](quint64) { refresh(); });
        connect(m_manager, &JobManager::jobChanged, this,
                [this](quint64) { refresh(); });
        connect(m_manager, &JobManager::jobFinished, this,
                [this](quint64) { refresh(); });
    }

    refresh();
}

quint64 JobCenterDialog::selectedJobId() const
{
    const int row = m_table->currentRow();
    if (row < 0)
        return 0;
    const QTableWidgetItem *item = m_table->item(row, 0);
    return item ? item->data(Qt::UserRole).toULongLong() : 0;
}

void JobCenterDialog::refresh()
{
    if (!m_manager)
        return;
    const quint64 selected = selectedJobId();
    const QList<JobInfo> jobs = m_manager->jobs();
    m_table->setRowCount(jobs.size());
    int selectedRow = -1;
    for (int row = 0; row < jobs.size(); ++row) {
        const JobInfo &info = jobs.at(row);
        auto *title = new QTableWidgetItem(info.title);
        title->setData(Qt::UserRole, info.id);
        title->setToolTip(info.inputs.join(QLatin1Char('\n')));
        m_table->setItem(row, 0, title);

        auto *state = new QTableWidgetItem(jobStateText(info.state));
        state->setForeground(QBrush(stateColor(info.state)));
        if (!info.message.isEmpty())
            state->setToolTip(info.message);
        m_table->setItem(row, 1, state);

        const QString progress = info.state == JobState::Running
                                     ? (info.progress >= 0
                                            ? tr("%1%").arg(info.progress)
                                            : tr("Working…"))
                                     : (info.state == JobState::Succeeded
                                            ? tr("100%")
                                            : QStringLiteral("—"));
        m_table->setItem(row, 2, new QTableWidgetItem(progress));

        QStringList inputNames;
        for (const QString &input : info.inputs)
            inputNames.append(QFileInfo(input).fileName());
        m_table->setItem(row, 3, new QTableWidgetItem(inputNames.join(QStringLiteral(", "))));

        m_table->setItem(row, 4, new QTableWidgetItem(info.outputDir));
        m_table->setItem(row, 5,
                         new QTableWidgetItem(
                             info.createdAt.isValid()
                                 ? QLocale().toString(info.createdAt, QLocale::ShortFormat)
                                 : QString()));

        if (info.id == selected)
            selectedRow = row;
    }
    if (selectedRow >= 0)
        m_table->selectRow(selectedRow);
    else if (m_table->rowCount() > 0)
        m_table->selectRow(0);
    updateButtons();
}

void JobCenterDialog::updateButtons()
{
    const quint64 id = selectedJobId();
    JobInfo info;
    if (m_manager && id != 0)
        info = m_manager->job(id);
    const bool active =
        info.state == JobState::Queued || info.state == JobState::Running;
    m_cancelButton->setEnabled(active);
    m_openButton->setEnabled(info.state == JobState::Succeeded &&
                             !info.outputs.isEmpty());
    m_folderButton->setEnabled(!info.outputDir.isEmpty());
}

}  // namespace df
