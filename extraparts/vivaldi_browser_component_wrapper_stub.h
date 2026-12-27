// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved.

#ifndef EXTRAPARTS_VIVALDI_BROWSER_COMPONENT_WRAPPER_STUB_H
#define EXTRAPARTS_VIVALDI_BROWSER_COMPONENT_WRAPPER_STUB_H

namespace vivaldi {

// Vivaldi VAB-12623: Registers a wrapper that does nothing, for builds without
// the extension APIs. Without it every wrapper call is a null dereference.
void CreateBrowserComponentWrapperStub();

}  // namespace vivaldi

#endif  // EXTRAPARTS_VIVALDI_BROWSER_COMPONENT_WRAPPER_STUB_H
