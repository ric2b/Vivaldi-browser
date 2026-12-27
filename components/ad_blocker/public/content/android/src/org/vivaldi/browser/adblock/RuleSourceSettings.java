// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;

import org.chromium.build.annotations.NullMarked;

/**
 * This is a collection of tweaks used when parsing the rules froma given source. They should be
 * customizable from the UI.
 */
@NullMarked
public class RuleSourceSettings {
    private final boolean mAllowAbpSnippets;
    private final boolean mNakedHostnameIsPureHost;
    private final boolean mUseWholeDocumentAllow;
    private final boolean mPureHostIsDocumentBlock;

    @CalledByNative
    public RuleSourceSettings(boolean allowAbpSnippets, boolean nakedHostnameIsPureHost,
            boolean useWholeDocumentAllow, boolean pureHostIsDocumentBlock) {
        mAllowAbpSnippets = allowAbpSnippets;
        mNakedHostnameIsPureHost = nakedHostnameIsPureHost;
        mUseWholeDocumentAllow = useWholeDocumentAllow;
        mPureHostIsDocumentBlock = pureHostIsDocumentBlock;
    }

    /**
     * If false, any present abp snippet rules will be ignored.
     */
    @CalledByNative
    public boolean getAllowAbpSnippets() {
        return mAllowAbpSnippets;
    }

    /**
     * If true, any rule that looks like just a host name will be converted to match only the host
     * part of the url.
     */
    @CalledByNative
    public boolean getNakedHostnameIsPureHost() {
        return mNakedHostnameIsPureHost;
    }

    /**
     * If true, any allow rule using the document type will cause all resources loaded by matching
     * documents to be allowed (ABP behavior).
     */
    @CalledByNative
    public boolean getUseWholeDocumentAllow() {
        return mUseWholeDocumentAllow;
    }

    /**
     * If true, rules that match on just the hostname of the url, including rules in hosts file
     * format will block the whole document if strict blocking is enabled.
     */
    @CalledByNative
    public boolean getPureHostIsDocumentBlock() {
        return mPureHostIsDocumentBlock;
    }
}
