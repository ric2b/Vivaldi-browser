// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "components/history/core/browser/history_service.h"

#include "base/task/single_thread_task_runner.h"
#include "base/threading/thread.h"
#include "components/history/core/browser/history_backend.h"
#include "components/history/core/browser/history_backend_runner.h"

namespace history {

base::CancelableTaskTracker::TaskId HistoryService::TopUrlsPerDay(
    size_t num_hosts,
    UrlVisitCount::TopUrlsPerDayCallback callback,
    base::CancelableTaskTracker* tracker) const {
  DCHECK(backend_runner_) << "History service being called after cleanup";
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  return tracker->PostTaskAndReplyWithResult(
      backend_runner_.get()->GetTaskRunner(), FROM_HERE,
      base::BindOnce(&HistoryBackend::TopUrlsPerDay, history_backend_.get(),
                     num_hosts),
      std::move(callback));
}

base::CancelableTaskTracker::TaskId HistoryService::VisitSearch(
    const QueryOptions& options,
    Visit::VisitsCallback callback,
    base::CancelableTaskTracker* tracker) const {
  DCHECK(backend_runner_) << "History service being called after cleanup";
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);

  return tracker->PostTaskAndReplyWithResult(
      backend_runner_.get()->GetTaskRunner(), FROM_HERE,
      base::BindOnce(&HistoryBackend::VisitSearch, history_backend_.get(),
                     options),
      std::move(callback));
}

}  // namespace history
