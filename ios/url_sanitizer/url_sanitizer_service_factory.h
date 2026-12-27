// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef IOS_URL_SANITIZER_URL_SANITIZER_SERVICE_FACTORY_H_
#define IOS_URL_SANITIZER_URL_SANITIZER_SERVICE_FACTORY_H_

#include <memory>

#include "base/no_destructor.h"
#include "ios/chrome/browser/shared/model/profile/profile_keyed_service_factory_ios.h"

class KeyedService;
class ProfileIOS;

namespace url_sanitizer {

class URLSanitizerService;

class URLSanitizerServiceFactory : public ProfileKeyedServiceFactoryIOS {
 public:
  static URLSanitizerService* GetForProfile(ProfileIOS* profile);
  static URLSanitizerService* GetForProfileIfExists(ProfileIOS* profile);
  static URLSanitizerServiceFactory* GetInstance();

 private:
  friend base::NoDestructor<URLSanitizerServiceFactory>;

  URLSanitizerServiceFactory();
  ~URLSanitizerServiceFactory() override;

  URLSanitizerServiceFactory(const URLSanitizerServiceFactory&) = delete;
  URLSanitizerServiceFactory& operator=(const URLSanitizerServiceFactory&) =
      delete;

  // ProfileKeyedServiceFactoryIOS implementation.
  std::unique_ptr<KeyedService> BuildServiceInstanceFor(
      ProfileIOS* profile) const override;
};

}  // namespace url_sanitizer

#endif  // IOS_URL_SANITIZER_URL_SANITIZER_SERVICE_FACTORY_H_
