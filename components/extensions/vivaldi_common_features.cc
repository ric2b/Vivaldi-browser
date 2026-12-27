// Copyright (c) 2018 Vivaldi Technologies AS. All rights reserved

#include "extensions/common/features/complex_feature.h"
#include "extensions/common/features/simple_feature.h"

namespace extensions {

bool ComplexFeature::IsVivaldiFeature() const {
  return descriptor().features.span()[0].config.vivaldi;
}

bool SimpleFeature::IsVivaldiFeature() const {
  return config().vivaldi;
}

}  // namespace extensions
