// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_RULE_SOURCE_IMPL_H_
#define COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_RULE_SOURCE_IMPL_H_

#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/uuid.h"
#include "components/ad_blocker/core/parser/adblock_rule_parser.h"
#include "components/ad_blocker/public/core/adblock_rule_source.h"

namespace network {
class SimpleURLLoader;
class SharedURLLoaderFactory;
}  // namespace network

namespace adblock_filter {
struct ParseResult;

class RuleSourceImpl : public RuleSource {
 public:
  using RulesCompiler = base::RepeatingCallback<std::optional<std::string>(
      const ParseResult& parse_result,
      const RuleParser::RuleSourceSettingsImpl& source_settings,
      const base::FilePath& output_path)>;

  using OnUpdatedCallback = base::RepeatingCallback<void(const RuleSource&)>;

  static constexpr std::string_view kDownloadedSuffix = "_raw.txt";
  static constexpr std::string_view kTrackerInfosSuffix = "_tracker_infos.json";
  class ValidatedLocation {
   public:
    static std::optional<ValidatedLocation> Create(Location location);

    ~ValidatedLocation();
    ValidatedLocation(ValidatedLocation&& other);
    ValidatedLocation& operator=(ValidatedLocation&& other);

    uint32_t id() { return id_; }

    Location location() { return location_; }

   private:
    ValidatedLocation(Location location);

    Location location_;
    uint32_t id_;
  };

  struct PresetData {
    std::string_view fallback_title;
    std::optional<int> description;
    Purpose main_purpose = Purpose::kOther;
    Purposes other_purposes;
    Countries countries;
    Languages languages;
    bool is_toggle_group = false;
    std::optional<int> index;
    CategoryGroup category_group = CategoryGroup::kAdBlocking;
  };

  struct PresetDetailsParams {
    base::Uuid id;
    const PresetData& data;
    std::optional<bool> matches_current_locale;
  };

  struct Params {
    ValidatedLocation location;

    RuleParser::RuleSourceSettingsImpl settings;
    BlockingCategories enabled_for_categories;
    Purpose purpose = Purpose::kOther;

    std::optional<std::string> rules_list_checksum;
    std::optional<std::string> parsed_title;
    std::optional<ParsedMetadata> parsed_metadata;
    std::optional<base::Time> next_fetch_time;
    std::optional<base::Time> last_update_time;
    std::optional<DownloadResult> last_download_result;
    std::optional<ReadResult> last_read_result;
  };

  class PresetDetailsImpl : public PresetDetails {
   public:
    explicit PresetDetailsImpl(PresetDetailsParams& params);
    ~PresetDetailsImpl() override;

    PresetDetailsImpl(const PresetDetailsImpl&) = delete;
    PresetDetailsImpl& operator=(const PresetDetailsImpl&) = delete;

    const base::Uuid& id() const { return id_; }
    const PresetData& data() const { return *data_; }

    bool HasToggleGroup() const override;
    std::optional<std::string> GetDescription() const override;
    Countries GetCountries() const override;
    Languages GetLanguages() const override;
    Purposes GetOtherPurposes() const override;
    int GetIndex() const override;
    std::optional<bool> GetMatchesCurrentLocale() const override;

   private:
    base::Uuid id_;
    const raw_ref<const PresetData> data_;
    std::optional<bool> matches_current_locale_;
  };

  RuleSourceImpl(
      const base::FilePath& profile_path,
      scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
      scoped_refptr<base::SequencedTaskRunner> file_task_runner,
      RulesCompiler rules_compiler,
      OnUpdatedCallback on_updated_callback,
      Params& params,
      std::optional<PresetDetailsParams> preset_details_params);
  ~RuleSourceImpl() override;
  RuleSourceImpl(const RuleSourceImpl&) = delete;
  RuleSourceImpl& operator=(const RuleSourceImpl&) = delete;

  // This will attempt to force a recompilation of the list. It behaves like a
  // regular fetch, except that if downloading fail, the last successful
  // download will be used for recompiling instead, to ensure continuity in
  // situations where compiled rules are obsoleted by an update.
  void Recompile();

  // Remove the files associated with `rule_source`. Note that the rule source
  // must be deleted immediately afterwards to prevent re-creation of the files.
  void Cleanup();

  const std::optional<std::string>& checksum() const {
    return rules_list_checksum_;
  }

  base::Time next_fetch_time() const { return next_fetch_time_; }
  const std::optional<PresetDetailsImpl>& preset_details_impl() const {
    return preset_details_;
  }
  const std::optional<std::string>& parsed_title() const {
    return parsed_title_;
  }
  RuleParser::RuleSourceSettingsImpl settings() const { return settings_; }

  /* Implementing RuleSource */
  void Fetch() override;
  uint32_t GetId() const override;
  const Location& GetLocation() const override;
  std::string GetPrintableSourceLocation() const override;
  const RuleSourceSettings& GetSettings() const override;
  void UpdateSettings(RuleSourceSettings settings) override;
  BlockingCategories GetEnabledForCategories() const override;
  TogglerTrait GetTogglerTrait() override;
  void SetPurpose(Purpose purpose) override;
  Purpose GetPurpose() const override;
  std::string GetTitle() const override;
  CategoryGroup GetCategoryGroup() const override;
  const std::optional<ParsedMetadata>& GetParsedMetadata() const override;
  const PresetDetails* GetPresetDetails() const override;
  std::optional<base::Time> GetLastUpdateTime() const override;
  std::optional<DownloadResult> GetDownloadResult() const override;
  std::optional<ReadResult> GetReadResult() const override;
  ErrorLevel GetErrorLevel() const override;
  bool IsFetching() const override;

 private:
  struct RulesProcessedResult;
  class TogglerImpl {
   public:
    using SetFetchEnabledCallback = base::RepeatingCallback<void(bool)>;

    TogglerImpl(base::RepeatingClosure on_updated_callback,
                SetFetchEnabledCallback set_fetch_enabled);
    virtual ~TogglerImpl();
    TogglerImpl(const TogglerImpl&) = delete;
    TogglerImpl& operator=(const TogglerImpl&) = delete;

    virtual BlockingCategories GetEnabledForCategories() const = 0;

   protected:
    void RunUpdateCallback();
    void SetFetchEnabled(bool enabled);

   private:
    base::RepeatingClosure on_updated_callback_;
    SetFetchEnabledCallback set_fetch_enabled_;
  };

  class CategoryWiseTogglerImpl : public virtual CategoryWiseToggler,
                                  public TogglerImpl {
   public:
    explicit CategoryWiseTogglerImpl(base::RepeatingClosure on_updated_callback,
                                     SetFetchEnabledCallback set_fetch_enabled,
                                     BlockingCategories enabled_for_categories,
                                     CategoryGroup category_group);
    ~CategoryWiseTogglerImpl() override;

    void EnableForCategory(BlockingCategory category) override;
    void DisableForCategory(BlockingCategory category) override;
    BlockingCategories GetEnabledForCategories() const override;

   private:
    BlockingCategories enabled_for_categories_;
    CategoryGroup category_group_;
  };

  class GroupWiseTogglerImpl : public GroupWiseToggler, public TogglerImpl {
   public:
    GroupWiseTogglerImpl(base::RepeatingClosure on_updated_callback,
                         SetFetchEnabledCallback set_fetch_enabled,
                         BlockingCategories preset_toggle_group,
                         bool enabled);
    ~GroupWiseTogglerImpl() override;

    void Enable() override;
    void Disable() override;
    BlockingCategories GetEnabledForCategories() const override;

   private:
    bool enabled_;
    BlockingCategories preset_toggle_group_;
  };

  using TogglerTraitImpl =
      std::variant<CategoryWiseTogglerImpl, GroupWiseTogglerImpl>;
  TogglerTraitImpl MakeTogglerTraitImpl(
      RuleSourceImpl::Params& params,
      std::optional<PresetDetailsParams>& preset_details_params);

  void StartUpdateTimer();
  void DoFetch();
  void DownloadRules();
  void OnRulesDownloaded(std::unique_ptr<network::SimpleURLLoader>,
                         base::FilePath file);
  void OnDownloadReplaced(bool success);
  void ReadRulesFromFile(bool from_previous_download,
                         const base::FilePath& file);
  void OnRulesProcessed(bool from_previous_download,
                        RulesProcessedResult result);

  void RunUpdateCallback();
  void SetFetchEnabled(bool enabled);

  static RulesProcessedResult ProcessRules(
      const base::FilePath& source_path,
      const base::FilePath& output_path,
      RulesCompiler rules_compiler,
      RuleParser::RuleSourceSettingsImpl source_settings);

  void UpdateNextFetchTime();
  void UpdateNextFetchTimeAfterFailure();

  scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory_;
  RulesCompiler rules_compiler_;
  scoped_refptr<base::SequencedTaskRunner> file_task_runner_;

  base::OneShotTimer update_timer_;
  bool is_fetching_ = false;
  bool needs_recompile_ = false;
  OnUpdatedCallback on_updated_callback_;

  uint32_t id_;
  Location location_;
  RuleParser::RuleSourceSettingsImpl settings_;
  TogglerTraitImpl toggler_;
  Purpose purpose_;
  std::optional<PresetDetailsImpl> preset_details_;
  std::optional<std::string> rules_list_checksum_;
  std::optional<std::string> parsed_title_;
  std::optional<ParsedMetadata> parsed_metadata_;
  base::Time next_fetch_time_;
  std::optional<base::Time> last_update_time_;
  std::optional<DownloadResult> last_download_result_;
  std::optional<ReadResult> last_read_result_;

  std::optional<base::FilePath> download_path_;
  base::FilePath compiled_rules_path_;
  base::WeakPtrFactory<RuleSourceImpl> weak_factory_{this};
};
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CORE_ADBLOCK_RULE_SOURCE_IMPL_H_
