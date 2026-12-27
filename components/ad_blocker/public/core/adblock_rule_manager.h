// Copyright (c) 2022 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_RULE_MANAGER_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_RULE_MANAGER_H_

#include <map>

#include "base/observer_list_types.h"
#include "base/types/expected.h"
#include "components/ad_blocker/public/core/adblock_rule_source.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "url/origin.h"

namespace base {
class SequencedTaskRunner;
}

namespace adblock_filter {
class RuleManager {
 public:
  // Represent either the category itself or the absence of selection, if the
  // optional is empty
  using BlockingCategoriesOverrides = std::map<std::string, SelectedCategory>;
  using OverridesSet = absl::flat_hash_set<std::string>;

  // GENERATED_JAVA_ENUM_PACKAGE: org.vivaldi.browser.adblock
  // For whole web page blocking, this indicated whether an override should
  enum class DocumentBlockingOverrideType {
    kPermanent,
    // Temporary overrides cannot be removed, but automatically expire after
    // 2 minutes.
    kTemporary,
  };

  // The UI specific informations attached to a blocking category.
  struct BlockingCategoryDetails {
    // Which blocking category these details apply to.
    BlockingCategory blocking_category;
    // The name of the blocking category (localized for default ones)
    std::string name;
    // The description of the blocking category (localized for default ones)
    std::string description;
    // Whether this is a default, non-removable, non-renamable category.
    bool is_default = false;
  };

  class Observer : public base::CheckedObserver {
   public:
    ~Observer() override;
    // A rule source was added, or the properties of a rule source have been
    // updated. Either because a fetch started or completed.
    virtual void OnRuleSourceUpdated(const RuleSource& rule_source) {}

    // The rule source with the given id was removed.
    virtual void OnRuleSourceRemoved(uint32_t source_id) {}

    // The name of a blocking category name did change. If name is nullopt, the
    // category should be considered to be removed (hidden from the user).
    // `was_added` is true if the name was previously empty. In this case, the
    // category was moved to the end of the available list, otherwise, its
    // position is unchanged.
    virtual void OnBlockingCategoryNameChanged(
        BlockingCategory category,
        bool was_added,
        const std::optional<std::string>& name) {}

    // The description of a blocking category name did change.
    virtual void OnBlockingCategoryDescriptionChanged(
        BlockingCategory category,
        const std::string& description) {}

    // The blocking category applying to all domains without override has
    // changed in the given group.
    virtual void OnGlobalBlockingCategoryChanged(CategoryGroup group,
                                                 SelectedCategory category) {}

    // The blocking category applying to a domain has changed in a given group,
    // or the override was removed. Both the domain and the category will be
    // nullopts if all overrides were cleared in that group.
    virtual void OnBlockingCategoryOverrideChanged(
        CategoryGroup group,
        const std::optional<std::string_view> domain,
        std::optional<SelectedCategory> category) {}

    // Whole web page blocking was enabled or disabled for one or more blocking
    // categories.
    virtual void OnDocumentBlockingCategoriesChanged(
        BlockingCategories categories) {}

    // Blocking of whole we page was overriden or ceased to be overriden for a
    // domain. Both `do_override` and `domain` will be nullopt if all overrides
    // were cleared.
    virtual void OnDocumentBlockingOverrideChanged(
        const std::optional<std::string_view> domain,
        std::optional<DocumentBlockingOverrideType> do_override) {}

    // Blocking of first party requests was enabled or disabled for one or more
    // blocking categories.
    virtual void OnFirstPartyBlockingCategoriesChanged(
        BlockingCategories categories) {}

    // Blocking of first party requests was overriden or ceased to be overriden
    // for a  domain. The domain will be nullopt if all overrides were cleared.
    virtual void OnFirstPartyBlockingOverrideChanged(
        const std::optional<std::string_view> domain,
        bool do_override) {}
  };

  virtual ~RuleManager();

  // Gives a name to a specific ad blocking category. Providing an empty
  // optional name causes the category to be removed from the list available for
  // the UI. Providing an empty blocking category is equivalent to using the
  // first possible removed category. in the UI. If both are empty, this is a(n
  // expensive) no-op. When setting the name for a removed category, it will be
  // moved at the end of the list provided for the UI.
  virtual bool SetAdBlockingCategoryName(
      std::optional<BlockingCategory> category,
      std::optional<std::string> name) = 0;

  // Provides a description for the given ad blocker category. This will only
  // succeed for enabled custom categories. Empty descriptions are allowed.
  virtual bool SetAdBlockingCategoryDescription(BlockingCategory category,
                                                std::string description) = 0;

  // Obtains the UI details for each blocking category that are part of `group`.
  // The categories are listed in the order in which they should appear in the
  // UI.
  virtual const std::vector<BlockingCategoryDetails>&
  GetBlockingCategoriesDetails(CategoryGroup group) const = 0;

  // Bring the enabled/disabled state of preset rule sources back to its initial
  // state (before customizations), for a given `category`. If
  // `disable_custom_sources` is true, then non-preset sources will all be
  // disabled also.
  virtual bool ResetBlockingCategoryPresets(BlockingCategory category,
                                            bool disable_custom_sources) = 0;

  // Adds a custom rule source, with the provided location, settings and
  // purpose. It will be added to the AdBlocking preset group and enabled for
  // the specified categories.
  virtual base::expected<uint32_t, std::string> AddRulesSource(
      RuleSource::Location location,
      RuleSourceSettings settings,
      RuleSource::Purpose purpose,
      std::optional<BlockingCategory> enable_for_category) = 0;

  // Removes the custom rule source with the provided id. Preset rule sources
  // cannot be removed.
  virtual bool DeleteRuleSource(uint32_t source_id) = 0;

  // Returns the rule source matching the given id, or nullptr if no matching id
  // is found.
  virtual RuleSource* GetRuleSource(uint32_t source_id) = 0;
  // Returns a map of all known rule sources, keyed by their id.
  virtual std::map<uint32_t, const RuleSource&> GetRuleSources() const = 0;
#if BUILDFLAG(IS_ANDROID)
  // Same as the above, using long as type key to help with JNI type conversions
  virtual std::map<int64_t, const RuleSource&> GetRuleSourcesInt64t() const = 0;
#endif  // BUILDFLAG(IS_ANDROID)

  // Returns true if any preset list with the partners tag is enabled in any
  // category.
  virtual bool HasPartnerListEnabled() const = 0;

  // Sets the selected `category` in a given `group`. This selection
  // applies to all domains which have no override for the same group. The
  // category must be part of that group unless it is an empty selection. The
  // rule sources enabled for this blocking category will be used when filtering
  // requests or hiding elements on those domains.
  virtual void SetGlobalBlockingCategory(CategoryGroup group,
                                         SelectedCategory category) = 0;

  // Obtains the list of which blocking category is selected for each group.
  // This category applies by default to all domains which have no override for
  // the same group.
  virtual const SelectedCategories& GetGlobalBlockingCategories() const = 0;

  // Select a different blocking `category` for a given `domain` and `group`. A
  // nullopt category parameter removes the override for the group. The selected
  // category must be valid for the group unless it is an empty selection. This
  // method fails if `domain` is not a valid domain.
  virtual bool SetBlockingCategoryOverride(
      std::string_view domain,
      CategoryGroup group,
      std::optional<SelectedCategory> category) = 0;

  // Obtains the list of all overrides set by SetBlockingCategoriesOverride for
  // a given group.
  virtual const BlockingCategoriesOverrides& GetAllBlockingCategoryOverrides(
      CategoryGroup group) const = 0;

  // Remove all overrides set by SetBlockingCategoriesOverride within a given
  // group.
  virtual void RemoveAllBlockingCategoryOverrides(CategoryGroup group) = 0;

  // Retrieves which blocking categories apply for an origin, for each group,
  // based on the global ones and overrides.
  virtual SelectedCategories GetBlockingCategoriesForOrigin(
      const url::Origin& origin) = 0;

  // Enable blocking of whole web pages for the specifid blocking category.
  virtual void EnableDocumentBlockingForCategory(BlockingCategory category) = 0;

  // Disable blocking of whole web pages for the specifid blocking category.
  virtual void DisableDocumentBlockingForCategory(
      BlockingCategory category) = 0;

  // Get the list of categories for which whole web page will be blocked.
  virtual BlockingCategories GetDocumentBlockingCategories() const = 0;

  // Override blocking of whole web pages for a specific domain. An override
  // means that pages from this domain will not be blocked. Note: Temporary
  // overrides are only expected to be applied from the document blocking
  // interstitial. Passing nullopt for `do_override` will remove the override.
  // Temporary overrides cannot be removed. This method fails if `domain` is not
  // a valid domain.
  virtual bool SetDocumentBlockingOverride(
      std::string_view domain,
      std::optional<DocumentBlockingOverrideType> do_override) = 0;

  // Obtains the list of all overrides set by SetDocumentBlockingOverride. This
  // does not retrieve temporary overrides.
  virtual const OverridesSet& GetAllDocumentBlockingOverrides() const = 0;

  // Removes all overrides set by SetDocumentBlockingOverride. This does not
  // remove temporary overrides.
  virtual void RemoveAllDocumentBlockingOverrides() = 0;

  // Retrieves whether whole web page blocking is overriden for a given origin.
  virtual std::optional<DocumentBlockingOverrideType>
  GetDocumentBlockingOverrideForOrigin(const url::Origin& origin) const = 0;

  // Enable blocking of first party requests for the specifid blocking category.
  virtual void EnableFirstPartyBlockingForCategory(
      BlockingCategory category) = 0;

  // Disable blocking of first party requests for the specifid blocking
  // category.
  virtual void DisableFirstPartyBlockingForCategory(
      BlockingCategory category) = 0;

  // Get the list of categories for which first party requests will be blocked.
  virtual BlockingCategories GetFirstPartyBlockingCategories() const = 0;

  // Override blocking of first party requests for a specific domain. An
  // override means that first party requests will not be blocked on this
  // domain. This method fails if `domain` is not a valid domain.
  virtual bool SetFirstPartyBlockingOverride(std::string_view domain,
                                             bool do_override) = 0;

  // Obtains the list of all overrides set by SetFirstPartyBlockingOverride.
  virtual const OverridesSet& GetAllFirstPartyBlockingOverrides() const = 0;

  // Removes all overrides set by setFirstPartyBlockingOverride.
  virtual void RemoveAllFirstPartyBlockingOverrides() = 0;

  // Retrieves whether blocking of first party requests is overriden for a given
  // origin.
  virtual bool GetFirstPartyBlockingOverrideForOrigin(
      const url::Origin& origin) const = 0;

  virtual void AddObserver(Observer* observer) = 0;
  virtual void RemoveObserver(Observer* observer) = 0;
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_RULE_MANAGER_H_
