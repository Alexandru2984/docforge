#pragma once

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTest>

#include "processing/JobManager.h"

namespace df {
namespace test {

inline bool waitForJob(JobManager *jobs, quint64 id, JobInfo *info = nullptr,
                       int timeoutMs = 90000)
{
    if (!jobs || id == 0)
        return false;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        const JobInfo job = jobs->job(id);
        if (job.state == JobState::Succeeded ||
            job.state == JobState::PartiallySucceeded ||
            job.state == JobState::Failed || job.state == JobState::Canceled ||
            job.state == JobState::Interrupted) {
            if (info)
                *info = job;
            return true;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QTest::qWait(20);
    }
    if (info)
        *info = jobs->job(id);
    return false;
}

}  // namespace test
}  // namespace df
