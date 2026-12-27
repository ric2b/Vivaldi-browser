// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;
import org.jni_zero.JniType;

import org.chromium.build.annotations.NullMarked;

/**
 * The UI specific informations attached to a blocking category.
 */
@NullMarked
public class BlockingCategoryDetails {
    private final @BlockingCategory int mBlockingCategory;
    private final String mName;
    private final String mDescription;
    private final boolean mIsDefault;

    @CalledByNative
    private BlockingCategoryDetails(
            @JniType("adblock_filter::BlockingCategory") @BlockingCategory int blockingCategory,
            @JniType("std::string") String name, @JniType("std::string") String description, boolean isDefault) {
        mBlockingCategory = blockingCategory;
        mName = name;
        mDescription = description;

        mIsDefault = isDefault;
    }

    public @BlockingCategory int getBlockingCategory() {
        return mBlockingCategory;
    }

    public String getName() {
        return mName;
    }

    public String getDescription() {
        return mDescription;
    }

    public boolean getIsDefault() {
        return mIsDefault;
    }
}
