// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;
import org.jni_zero.JniType;

import org.chromium.build.annotations.NullMarked;
import org.chromium.build.annotations.Nullable;

/**
 * This represent a category selection among the categories of a group. It contains a null
 * BlockingCategory if no category is selected, which effectively disables the group.
 */
@NullMarked
public class SelectedCategory {
    private final @Nullable @BlockingCategory Integer mBlockingCategory;

    @CalledByNative
    public SelectedCategory(@JniType("std::optional<adblock_filter::BlockingCategory>") @Nullable
            @BlockingCategory Integer blockingCategory) {
        mBlockingCategory = blockingCategory;
    }

    @CalledByNative
    public @JniType("std::optional<adblock_filter::BlockingCategory>") @Nullable
    @BlockingCategory Integer getBlockingCategory() {
        return mBlockingCategory;
    }
}
