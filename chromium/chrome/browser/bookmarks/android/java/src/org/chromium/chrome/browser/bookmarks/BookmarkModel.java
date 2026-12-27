// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

package org.chromium.chrome.browser.bookmarks;

import org.chromium.base.Callback;
import org.chromium.base.ObserverList;
import org.chromium.base.ResettersForTesting;
import org.chromium.base.ThreadUtils;
import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;
import org.chromium.chrome.browser.partnerbookmarks.PartnerBookmark;
import org.chromium.chrome.browser.profiles.Profile;
import org.chromium.chrome.browser.tab.Tab;
import org.chromium.components.bookmarks.BookmarkId;
import org.chromium.components.bookmarks.BookmarkItem;
import org.chromium.components.bookmarks.BookmarkType;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Objects;
import java.util.Set;

// Vivaldi
import java.io.File;

import org.chromium.build.BuildConfig;
import org.chromium.base.PathUtils;
import org.chromium.base.task.AsyncTask;
import org.chromium.url.GURL;

/**
 * A class that encapsulates {@link BookmarkBridge} and provides extra features such as undo, large
 * icon fetching, reader mode url redirecting, etc. This class should serve as the single class for
 * the UI to acquire data from the backend.
 */
@NullMarked
public class BookmarkModel extends BookmarkBridge {
    private static @Nullable BookmarkModel sInstanceForTesting;

    // Vivaldi
    private static final boolean THUMBNAILS_ENABLED = true;
    // End Vivaldi

    /** Set an instance for testing. */
    public static void setInstanceForTesting(BookmarkModel bookmarkModel) {
        sInstanceForTesting = bookmarkModel;
        ResettersForTesting.register(() -> sInstanceForTesting = null);
    }

    /** Sets a pre-configured runnable which loads the partner bookmarks shim. */
    public static void setPartnerBookmarkIteratorProvider(
            PartnerBookmarkIteratorProvider provider) {
        BookmarkBridge.setPartnerBookmarkIteratorProvider(provider);
    }

    /** Provider for the PartnerBookmark iterator. */
    public interface PartnerBookmarkIteratorProvider {
        /** Fetches the iterator of PartnerBookmarks and notifies the callback when ready. */
        void getIterator(Callback<PartnerBookmark.BookmarkIterator> iterator);
    }

    /**
     * Observer that listens to delete event. This interface is used by undo controllers to know
     * which bookmarks were deleted. Note this observer only listens to events that go through
     * bookmark model.
     */
    public interface BookmarkDeleteObserver {

        /**
         * Callback being triggered immediately before bookmarks are deleted.
         *
         * @param titles All titles of the bookmarks to be deleted.
         * @param isUndoable Whether the deletion is undoable.
         */
        void onDeleteBookmarks(String[] titles, boolean isUndoable);
    }

    private final ObserverList<BookmarkDeleteObserver> mDeleteObservers = new ObserverList<>();

    /**
     * Provides an instance of the bookmark model for the provided profile.
     *
     * @param profile A profile for which the bookmark model is provided.
     * @return An instance of the bookmark model.
     */
    public static final BookmarkModel getForProfile(Profile profile) {
        assert profile != null;
        if (sInstanceForTesting != null) {
            return sInstanceForTesting;
        }

        ThreadUtils.assertOnUiThread();
        return BookmarkBridge.getForProfile(profile);
    }

    BookmarkModel(long nativeBookmarkBridge, Profile profile) {
        super(nativeBookmarkBridge, profile);
    }

    /**
     * Add an observer that listens to delete events that go through the bookmark model.
     *
     * @param observer The observer to add.
     */
    void addDeleteObserver(BookmarkDeleteObserver observer) {
        mDeleteObservers.addObserver(observer);
    }

    /**
     * Remove the observer from listening to bookmark deleting events.
     *
     * @param observer The observer to remove.
     */
    void removeDeleteObserver(BookmarkDeleteObserver observer) {
        mDeleteObservers.removeObserver(observer);
    }

    /**
     * Delete one or multiple bookmarks from model. If more than one bookmarks are passed here, this
     * method will group these delete operations into one undo bundle so that later if the user
     * clicks undo, all bookmarks deleted here will be restored.
     *
     * @param bookmarks Bookmarks to delete. Note this array should not contain a folder and its
     *     children, because deleting folder will also remove all its children, and deleting
     *     children once more will cause errors.
     * Vivaldi specific: Move one or multiple bookmarks to the Trash folder. For Vivaldi, 'undo'
     * is disabled.
     */
    public void deleteBookmarks(BookmarkId... bookmarks) {
        deleteBookmarks(/* originator= */ null, bookmarks);
    }

    /**
     * Deletes bookmarks.
     *
     * @param originator If non-null, only this observer is notified (preventing duplicate snackbars
     *     across multi-window setups). If null, all registered observers are notified.
     * @param bookmarks Bookmarks to delete.
     */
    public void deleteBookmarks(
            @Nullable BookmarkDeleteObserver originator, BookmarkId... bookmarks) {
        assert bookmarks != null && bookmarks.length > 0;
        // Vivaldi - Reading list changes
        boolean isReadingListItem = false;
        for (BookmarkId bookmarkId : bookmarks) {
            if (bookmarkId.getType() == BookmarkType.READING_LIST) {
                isReadingListItem = true;
                break;
            }
        }
        if (BuildConfig.IS_VIVALDI && !isReadingListItem) {
            deleteBookmarksPublic(bookmarks);
            return;
        }

        // Store all titles of bookmarks.
        List<String> titles = new ArrayList<>();
        boolean isUndoable = true;

        startGroupingUndos();
        for (BookmarkId bookmarkId : bookmarks) {
            BookmarkItem bookmarkItem = getBookmarkById(bookmarkId);
            if (bookmarkItem == null) continue;
            isUndoable &= (bookmarkId.getType() == BookmarkType.NORMAL);
            titles.add(bookmarkItem.getTitle());
            deleteBookmark(bookmarkId);
        }
        endGroupingUndos();

        String[] titlesArray = titles.toArray(new String[0]);
        if (originator != null) {
            originator.onDeleteBookmarks(titlesArray, isUndoable);
        } else {
            for (BookmarkDeleteObserver observer : mDeleteObservers) {
                observer.onDeleteBookmarks(titlesArray, isUndoable);
            }
        }
    }

    /**
     * Calls {@link BookmarkBridge#moveBookmark(BookmarkId, BookmarkId, int)} for the given bookmark
     * list. The bookmarks are appended at the end.
     */
    public void moveBookmarks(List<BookmarkId> bookmarkIds, BookmarkId newParentId) {
        if (BuildConfig.IS_VIVALDI) {
            List<BookmarkId> list = getChildIDsVivaldi(newParentId,
                    true, true, false);
            int appendIndex = list.size();
            for (int i = 0; i < bookmarkIds.size(); ++i) {
                moveBookmark(bookmarkIds.get(i), newParentId, appendIndex+i);
            }
            return;
        }

        Set<BookmarkId> existingChildren = new HashSet<>(getChildIds(newParentId));
        int appendIndex = getChildCount(newParentId);
        for (BookmarkId child : bookmarkIds) {
            if (!existingChildren.contains(child)) {
                moveBookmark(child, newParentId, appendIndex++);
            }
        }
    }

    /**
     * @see org.chromium.chrome.browser.bookmarks.BookmarkItem#getTitle()
     */
    public String getBookmarkTitle(BookmarkId bookmarkId) {
        BookmarkItem bookmarkItem = getBookmarkById(bookmarkId);
        if (bookmarkItem == null) return "";
        return bookmarkItem.getTitle();
    }

    /**
     * @return The id of the default folder to view bookmarks.
     */
    public @Nullable BookmarkId getDefaultFolderViewLocation() {
        /*
          Vivaldi: Vivaldi uses the Desktop folder aka the "Bookmark bar node" as
          the root shown in Bookmarks manager/panel
         */
        if (BuildConfig.IS_VIVALDI)
            return getDesktopFolderId();

        if (BookmarkUtils.isDesktopBookmarksLayoutEnabled()) {
            BookmarkId desktopFolder =
                    areAccountBookmarkFoldersActive()
                            ? getAccountDesktopFolderId()
                            : getDesktopFolderId();
            if (desktopFolder != null && doesBookmarkExist(desktopFolder)) {
                return desktopFolder;
            }
        }
        return getRootFolderId();
    }

    /**
     * @param tab Tab whose current URL is checked against.
     * @return {@code true} if the current tab URL has a bookmark associated with it. If the
     *     bookmark backend is not loaded, return {@code false}.
     */
    public boolean hasBookmarkIdForTab(@Nullable Tab tab) {
        if (tab == null) return false;
        // Vivaldi Ref. VAB-9205
        if (BookmarkBridge.getForProfile(tab.getProfile()).isBookmarkModelLoaded()) {
            BookmarkId id = getUserBookmarkIdForTab(tab);
            if (id != null && isInsideTrashFolder(id)) return false;
        }
        return isBookmarked(tab.getOriginalUrl());
    }

    /**
     * @param tab Tab whose current URL is checked against.
     * @return BookmarkId or {@link null} if bookmark backend is not loaded.
     */
    public @Nullable BookmarkId getUserBookmarkIdForTab(@Nullable Tab tab) {
        if (tab == null) return null;
        return getMostRecentlyAddedUserBookmarkIdForUrl(tab.getOriginalUrl());
    }

    /** Returns whether the given folder is a reading list folder. */
    public boolean isReadingListFolder(@Nullable BookmarkId folderId) {
        if (folderId == null) {
            return false;
        }

        return Objects.equals(folderId, getLocalOrSyncableReadingListFolder())
                || Objects.equals(folderId, getAccountReadingListFolder());
    }

    /** Returns whether the given id is a special folder. */
    public boolean isSpecialFolder(BookmarkItem item) {
        return item != null && Objects.equals(item.getParentId(), getRootFolderId());
    }

    /** Vivaldi **/
    public void moveBookmarksPublic(List<BookmarkId> bookmarkIds, BookmarkId newParentId) {
        moveBookmarks(bookmarkIds, newParentId);
    }

    public boolean isInsideTrashFolder(@Nullable BookmarkId bookmarkId) {
        return bookmarkId != null && isChildOfTrashNode(bookmarkId);
    }

    public boolean isInsideSpeedDialFolder(BookmarkId id) {
        BookmarkItem item = getBookmarkById(id);
        if (item == null) return false;
        BookmarkId parentId = item.getParentId();
        while (parentId != null) {
            BookmarkItem parent = getBookmarkById(parentId);
            if (parent != null && parent.isSpeeddial()) {
                return true;
            } else if (parent == null)
                return false;
            parentId = parent.getParentId();
        }
        return false;
    }

    /**
     * Vivaldi specific delete to handle moving items to trash instead of deleting immediately
     * NOTE: This version does not handle undo
     */
    public void deleteBookmarksPublic(BookmarkId... bookmarks) {
        assert bookmarks != null && bookmarks.length > 0;
        // Store all titles of bookmarks.
        List<String> titles = new ArrayList<>();
        BookmarkId trashFolderId = getTrashFolderId();
        if (trashFolderId != null) {
            int appendIndex = getChildCount(trashFolderId);
            List<String> filesToDelete = new ArrayList<>();
            for (BookmarkId bookmarkId : bookmarks) {
                BookmarkItem bookmarkItem = getBookmarkById(bookmarkId);
                if (bookmarkItem == null) continue;
                titles.add(bookmarkItem.getTitle());
                if (bookmarkItem.getParentId().equals(trashFolderId)) {
                    if (THUMBNAILS_ENABLED) filesToDelete.add(bookmarkItem.getGUID());
                    // This should not happen here
                    if (!isRemovedPartnerListNode(bookmarkId))
                        deleteBookmark(bookmarkId);
                } else
                    moveBookmark(bookmarkId, trashFolderId, appendIndex++);
            }

            if (THUMBNAILS_ENABLED && !filesToDelete.isEmpty()) deleteThumbnailFiles(filesToDelete);

            for (BookmarkDeleteObserver observer : mDeleteObservers) {
                observer.onDeleteBookmarks(titles.toArray(new String[titles.size()]), false);
            }
        }
    }

    /* Vivaldi */
    public @Nullable BookmarkId getDefaultFolder() {
        return getDesktopFolderId();
    }

    /* Vivaldi */
    public boolean isBookmarkedInFolder(BookmarkId folderId, String url) {
        BookmarkItem item = getBookmarkById(folderId);
        if (item != null) {
            return folderId != null && isURLAddedToFolderLocal(folderId, url);
        }
        return false;
    }

    /* Vivaldi */
    public boolean isURLAddedToFolderLocal(BookmarkId folderId, String url) {
        return isURLAddedToFolder(folderId.getId(), new GURL(url));
    }


    public static void deleteThumbnailFiles(List<String> files) {
        for (String file : files) {
            deleteFileAsync(file);
        }
    }

    private static void deleteFileAsync(final String file) {
        new AsyncTask<Boolean>() {
            @Override
            protected Boolean doInBackground() {
                File stateFile = new File(getThumbnailFolderPath(), file + ".jpg");
                if (stateFile.exists()) {
                    return stateFile.delete();
                }
                return false;
            }

            @Override
            protected void onPostExecute(Boolean result) {}
        }.executeOnExecutor(AsyncTask.SERIAL_EXECUTOR);
    }

    private static String getThumbnailFolderPath() {
        return PathUtils.getDataDirectory() + "/Default/VivaldiThumbnails/";
    }
    // End Vivaldi
}
