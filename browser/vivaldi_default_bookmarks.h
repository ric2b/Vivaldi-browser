// Copyright 2019 Vivaldi Technologies. All rights reserved.
//

#ifndef BROWSER_VIVALDI_DEFAULT_BOOKMARKS_H_
#define BROWSER_VIVALDI_DEFAULT_BOOKMARKS_H_

#include <set>

#include "base/functional/callback.h"
#include "base/uuid.h"
#include "base/values.h"

class PrefService;

namespace favicon {
class FaviconService;
}

namespace bookmarks {
class BookmarkModel;
}

namespace vivaldi_default_bookmarks {

using FaviconServiceGetter =
    base::RepeatingCallback<favicon::FaviconService*()>;

class UpdaterClient {
 public:
  virtual ~UpdaterClient();
  virtual bookmarks::BookmarkModel* GetBookmarkModel() = 0;
  virtual FaviconServiceGetter GetFaviconServiceGetter() = 0;
  virtual PrefService* GetPrefService() = 0;
  virtual const std::string& GetApplicationLocale() = 0;
};

using UpdateCallback = base::OnceCallback<
    void(bool ok, bool no_version, const std::string& locale)>;
void UpdatePartners(std::unique_ptr<UpdaterClient> client,
                    UpdateCallback callback = UpdateCallback());
std::set<base::Uuid> ReadRemovedPartners(
    const base::ListValue& deleted_partners,
    bool& upgraded_old_id);

std::set<base::Uuid> ReadRemovedPartnersFromModel(
    bookmarks::BookmarkModel* model);
void RemoveAllPartnerBookmarks(bookmarks::BookmarkModel* model);
void SyncRemovedPartnersToModel(bookmarks::BookmarkModel* model,
                                const std::set<base::Uuid>& removed_partners);
// Reads the legacy synced deleted_partners pref.
std::set<base::Uuid> ReadRemovedPartnersFromPref(PrefService* prefs);

}  // namespace vivaldi_default_bookmarks

#endif  // BROWSER_VIVALDI_DEFAULT_BOOKMARKS_H_
