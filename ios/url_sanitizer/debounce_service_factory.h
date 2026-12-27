// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef IOS_URL_SANITIZER_DEBOUNCE_SERVICE_FACTORY_H_
#define IOS_URL_SANITIZER_DEBOUNCE_SERVICE_FACTORY_H_

#include <memory>

#include "base/no_destructor.h"
#include "ios/chrome/browser/shared/model/profile/profile_keyed_service_factory_ios.h"

class KeyedService;
class ProfileIOS;

namespace debounce {

class DebounceService;

class DebounceServiceFactory : public ProfileKeyedServiceFactoryIOS {
 public:
  static DebounceService* GetForProfile(ProfileIOS* profile);
  static DebounceService* GetForProfileIfExists(ProfileIOS* profile);
  static DebounceServiceFactory* GetInstance();

 private:
  friend base::NoDestructor<DebounceServiceFactory>;

  DebounceServiceFactory();
  ~DebounceServiceFactory() override;

  DebounceServiceFactory(const DebounceServiceFactory&) = delete;
  DebounceServiceFactory& operator=(const DebounceServiceFactory&) = delete;

  std::unique_ptr<KeyedService> BuildServiceInstanceFor(
      ProfileIOS* profile) const override;
};

}  // namespace debounce

#endif  // IOS_URL_SANITIZER_DEBOUNCE_SERVICE_FACTORY_H_
