// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef IOS_URL_SANITIZER_QUERY_FILTER_SERVICE_FACTORY_H_
#define IOS_URL_SANITIZER_QUERY_FILTER_SERVICE_FACTORY_H_

#include <memory>

#include "base/no_destructor.h"
#include "ios/chrome/browser/shared/model/profile/profile_keyed_service_factory_ios.h"

class KeyedService;
class ProfileIOS;

namespace query_filter {

class QueryFilterService;

class QueryFilterServiceFactory : public ProfileKeyedServiceFactoryIOS {
 public:
  static QueryFilterService* GetForProfile(ProfileIOS* profile);
  static QueryFilterService* GetForProfileIfExists(ProfileIOS* profile);
  static QueryFilterServiceFactory* GetInstance();

 private:
  friend base::NoDestructor<QueryFilterServiceFactory>;

  QueryFilterServiceFactory();
  ~QueryFilterServiceFactory() override;

  QueryFilterServiceFactory(const QueryFilterServiceFactory&) = delete;
  QueryFilterServiceFactory& operator=(const QueryFilterServiceFactory&) =
      delete;

  std::unique_ptr<KeyedService> BuildServiceInstanceFor(
      ProfileIOS* profile) const override;
};

}  // namespace query_filter

#endif  // IOS_URL_SANITIZER_QUERY_FILTER_SERVICE_FACTORY_H_
