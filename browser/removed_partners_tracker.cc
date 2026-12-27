// Copyright (c) 2023 Vivaldi Technologies AS. All rights reserved

#include "browser/removed_partners_tracker.h"

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "browser/vivaldi_default_bookmarks.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/vivaldi_bookmark_kit.h"
#include "components/bookmarks/vivaldi_partners.h"
#include "components/prefs/pref_service.h"
#include "prefs/vivaldi_pref_names.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"

namespace vivaldi_partners {

// To determine meta data changes for which we should clear the partner id
class RemovedPartnersTracker::MetaInfoChangeFilter {
 public:
  MetaInfoChangeFilter(const bookmarks::BookmarkNode* node)
      : id_(node->id()),
        speeddial_(vivaldi_bookmark_kit::GetSpeeddial(node)),
        bookmarkbar_(vivaldi_bookmark_kit::GetBookmarkbar(node)),
        description_(vivaldi_bookmark_kit::GetDescription(node)),
        nickname_(vivaldi_bookmark_kit::GetNickname(node)) {}
  bool HasChanged(const bookmarks::BookmarkNode* node) {
    if (id_ == node->id() &&
        speeddial_ == vivaldi_bookmark_kit::GetSpeeddial(node) &&
        bookmarkbar_ == vivaldi_bookmark_kit::GetBookmarkbar(node) &&
        description_ == vivaldi_bookmark_kit::GetDescription(node) &&
        nickname_ == vivaldi_bookmark_kit::GetNickname(node)) {
      return false;
    }
    return true;
  }

 private:
  int64_t id_;
  bool speeddial_;
  bool bookmarkbar_;
  std::string description_;
  std::string nickname_;
};

#if !BUILDFLAG(IS_IOS)
/*static*/
void RemovedPartnersTracker::Create(Profile* profile,
                                    bookmarks::BookmarkModel* model) {
  new RemovedPartnersTracker(profile, model);
}
#else
/*static*/
void RemovedPartnersTracker::Create(PrefService* prefs,
                                    bookmarks::BookmarkModel* model) {
  new RemovedPartnersTracker(prefs, model);
}
#endif  // !IS_IOS

#if !BUILDFLAG(IS_IOS)
RemovedPartnersTracker::RemovedPartnersTracker(Profile* profile,
                                               bookmarks::BookmarkModel* model)
    : model_(model), prefs_(profile->GetPrefs()), profile_(profile) {
  model_->AddObserver(this);
  if (model_->loaded())
    BookmarkModelLoaded(false);
}
#else
RemovedPartnersTracker::RemovedPartnersTracker(PrefService* prefs,
                                               bookmarks::BookmarkModel* model)
    : model_(model), prefs_(prefs) {
  model_->AddObserver(this);
  if (model_->loaded())
    BookmarkModelLoaded(model);
}
#endif  // !IS_IOS

RemovedPartnersTracker::~RemovedPartnersTracker() {
  model_->RemoveObserver(this);
}

void RemovedPartnersTracker::BookmarkNodeAdded(
    const bookmarks::BookmarkNode* parent,
    size_t index,
    bool added_by_user) {
  if (vivaldi_bookmark_kit::ScopedBookmarkUpdateActive::IsActive()) {
    return;
  }
  const bookmarks::BookmarkNode* node = parent->children()[index].get();
  if (vivaldi_bookmark_kit::GetPartner(node).is_valid() &&
      !prefs_->GetBoolean(vivaldiprefs::kPolicyEnableDefaultBookmarks)) {
    ScheduleBlockedPartnersRemoval();
  }
}

void RemovedPartnersTracker::BookmarkNodeChanged(
    const bookmarks::BookmarkNode* node) {
  TrackRemovals(node, false);
}

void RemovedPartnersTracker::OnWillRemoveBookmarks(
    const bookmarks::BookmarkNode* parent,
    size_t old_index,
    const bookmarks::BookmarkNode* node,
    const base::Location& location) {
  TrackRemovals(node, true);
}

void RemovedPartnersTracker::OnWillChangeBookmarkMetaInfo(
    const bookmarks::BookmarkNode* node) {
  // No need to filter on upgrade
  if (!vivaldi_bookmark_kit::ScopedBookmarkUpdateActive::IsActive()) {
    change_filter_ = std::make_unique<MetaInfoChangeFilter>(node);
  }
}

void RemovedPartnersTracker::BookmarkMetaInfoChanged(
    const bookmarks::BookmarkNode* node) {
  if (change_filter_ && change_filter_->HasChanged(node)) {
    TrackRemovals(node, false);
  }
  change_filter_.reset();
}

void RemovedPartnersTracker::BookmarkModelLoaded(bool ids_reassigned) {
  ScheduleRemovedPartnersSync();
}

void RemovedPartnersTracker::BookmarkModelBeingDeleted() {
  delete this;
}

void RemovedPartnersTracker::SaveRemovedPartners() {
  base::ListValue removed_partners_list;

  for (const auto& removed_partner : removed_partners_) {
    removed_partners_list.Append(removed_partner.AsLowercaseString());
  }

  prefs_->SetList(vivaldiprefs::kBookmarksDeletedPartners,
                  std::move(removed_partners_list));
}

void RemovedPartnersTracker::TrackRemovals(const bookmarks::BookmarkNode* node,
                                           bool recursive) {
  if (vivaldi_bookmark_kit::ScopedBookmarkUpdateActive::IsActive()) {
    return;
  }
  DoTrackRemovals(node, recursive);
  ScheduleRemovedPartnersSync();
}

void RemovedPartnersTracker::ScheduleRemovedPartnersSync() {
  if (sync_scheduled_) {
    return;
  }
  sync_scheduled_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&RemovedPartnersTracker::SyncRemovedPartners,
                                weak_factory_.GetWeakPtr()));
}

void RemovedPartnersTracker::SyncRemovedPartners() {
  sync_scheduled_ = false;
  removed_partners_.merge(
      vivaldi_default_bookmarks::ReadRemovedPartnersFromModel(model_));
  removed_partners_.merge(
      vivaldi_default_bookmarks::ReadRemovedPartnersFromPref(prefs_));
  vivaldi_default_bookmarks::SyncRemovedPartnersToModel(model_,
                                                        removed_partners_);
  // TODO(VB-125831): drop SaveRemovedPartners() and
  // ReadRemovedPartnersFromPref()
  // after most of the clients had chance to migrate.
  SaveRemovedPartners();
}

void RemovedPartnersTracker::DoTrackRemovals(
    const bookmarks::BookmarkNode* node,
    bool recursive) {
  base::Uuid partner_id = vivaldi_bookmark_kit::GetPartner(node);
  if (partner_id.is_valid()) {
    removed_partners_.insert(partner_id);
    vivaldi_bookmark_kit::RemovePartnerId(model_, node);
  }
  if (recursive) {
    for (auto& it : node->children()) {
      DoTrackRemovals(it.get(), true);
    }
  }
}

void RemovedPartnersTracker::ScheduleBlockedPartnersRemoval() {
  if (blocked_partners_removal_scheduled_) {
    return;
  }
  blocked_partners_removal_scheduled_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&RemovedPartnersTracker::RemoveBlockedPartners,
                                weak_factory_.GetWeakPtr()));
}

void RemovedPartnersTracker::RemoveBlockedPartners() {
  blocked_partners_removal_scheduled_ = false;
  vivaldi_default_bookmarks::RemoveAllPartnerBookmarks(model_);
}

#if !BUILDFLAG(IS_IOS)
void RemovedPartnersTracker::OnProfileMarkedForPermanentDeletion(
    Profile* profile) {
  if (profile_ == profile) {
    delete this;
  }
}
#endif  // !BUILDFLAG(IS_IOS)

}  // namespace vivaldi_partners
