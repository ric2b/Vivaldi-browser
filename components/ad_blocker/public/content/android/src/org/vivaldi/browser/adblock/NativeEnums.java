// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

package org.vivaldi.browser.adblock;

import org.jni_zero.CalledByNative;
import org.jni_zero.JniType;

import org.chromium.build.annotations.NullMarked;

import java.util.ArrayList;
import java.util.BitSet;
import java.util.List;

@NullMarked

/**
 * Used by native code to handle the conversion between C++ EnumSets and Java BitSet
 */
public final class NativeEnums {
    private NativeEnums() {}

    @CalledByNative
    public static BitSet createBitSet(@JniType("std::string") String bitString) {
        int length = bitString.length();
        BitSet result = new BitSet(length);
        for (int i = 0; i < length; i++) {
            if (bitString.charAt(i) == '1') {
                result.set(length - (i + 1));
            } else {
                assert bitString.charAt(i) == '0';
            }
        }
        return result;
    }

    @CalledByNative
    public static @JniType("std::vector<int>") int[] getBitsetInts(BitSet bitSet) {
        return bitSet.stream().toArray();
    }
}
