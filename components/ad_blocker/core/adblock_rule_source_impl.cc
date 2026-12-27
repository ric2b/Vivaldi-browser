// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/core/adblock_rule_source_impl.h"

#include "base/files/file_util.h"
#include "base/files/memory_mapped_file.h"
#include "base/hash/hash.h"
#include "base/json/json_string_value_serializer.h"
#include "base/rand_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "components/ad_blocker/core/parser/adblock_ruleset_file_parser.h"
#include "components/ad_blocker/core/parser/ddg_rules_parser.h"
#include "components/ad_blocker/core/types.h"
#include "components/ad_blocker/core/utils.h"
#include "net/base/load_flags.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"
#include "ui/base/l10n/l10n_util.h"
#include "vivaldi/app/grit/vivaldi_native_strings.h"

namespace adblock_filter {

namespace {
constexpr base::TimeDelta kMinTimeBetweenUpdates = base::Hours(1);
constexpr base::TimeDelta kMaxTimeBetweenUpdates = base::Days(14);
constexpr base::TimeDelta kDefaultTimeBetweenUpdates = base::Days(1);
constexpr base::TimeDelta kUpdateTimeJitter = base::Minutes(30);

constexpr int64_t kMemoryMapThreshold = 64 * 1024;
constexpr int64_t kMaxRuleFileSize = 50 * 1024 * 1024;

static constexpr auto kCountryToCountryName =
    base::MakeFixedFlatMap<RuleSource::Country, int>({
        {RuleSource::Country::kAlgeria, IDS_VIVALDI_ADBLOCKER_COUNTRY_DZ},
        {RuleSource::Country::kArgentina, IDS_VIVALDI_ADBLOCKER_COUNTRY_AR},
        {RuleSource::Country::kAustria, IDS_VIVALDI_ADBLOCKER_COUNTRY_AT},
        {RuleSource::Country::kBelgium, IDS_VIVALDI_ADBLOCKER_COUNTRY_BE},
        {RuleSource::Country::kBulgaria, IDS_VIVALDI_ADBLOCKER_COUNTRY_BG},
        {RuleSource::Country::kBrazil, IDS_VIVALDI_ADBLOCKER_COUNTRY_BR},
        {RuleSource::Country::kCanada, IDS_VIVALDI_ADBLOCKER_COUNTRY_CA},
        {RuleSource::Country::kChina, IDS_VIVALDI_ADBLOCKER_COUNTRY_CN},
        {RuleSource::Country::kColombia, IDS_VIVALDI_ADBLOCKER_COUNTRY_CO},
        {RuleSource::Country::kCroatia, IDS_VIVALDI_ADBLOCKER_COUNTRY_HR},
        {RuleSource::Country::kCyprus, IDS_VIVALDI_ADBLOCKER_COUNTRY_CY},
        {RuleSource::Country::kCzechia, IDS_VIVALDI_ADBLOCKER_COUNTRY_CZ},
        {RuleSource::Country::kDenmark, IDS_VIVALDI_ADBLOCKER_COUNTRY_DK},
        {RuleSource::Country::kEgypt, IDS_VIVALDI_ADBLOCKER_COUNTRY_EG},
        {RuleSource::Country::kEstonia, IDS_VIVALDI_ADBLOCKER_COUNTRY_EE},
        {RuleSource::Country::kFinland, IDS_VIVALDI_ADBLOCKER_COUNTRY_FI},
        {RuleSource::Country::kFrance, IDS_VIVALDI_ADBLOCKER_COUNTRY_FR},
        {RuleSource::Country::kIceland, IDS_VIVALDI_ADBLOCKER_COUNTRY_IS},
        {RuleSource::Country::kIndia, IDS_VIVALDI_ADBLOCKER_COUNTRY_IN},
        {RuleSource::Country::kIsrael, IDS_VIVALDI_ADBLOCKER_COUNTRY_IL},
        {RuleSource::Country::kItaly, IDS_VIVALDI_ADBLOCKER_COUNTRY_IT},
        {RuleSource::Country::kIndonesia, IDS_VIVALDI_ADBLOCKER_COUNTRY_ID},
        {RuleSource::Country::kGermany, IDS_VIVALDI_ADBLOCKER_COUNTRY_DE},
        {RuleSource::Country::kGreece, IDS_VIVALDI_ADBLOCKER_COUNTRY_GR},
        {RuleSource::Country::kHungary, IDS_VIVALDI_ADBLOCKER_COUNTRY_HU},
        {RuleSource::Country::kKazakhstan, IDS_VIVALDI_ADBLOCKER_COUNTRY_KZ},
        {RuleSource::Country::kKorea, IDS_VIVALDI_ADBLOCKER_COUNTRY_KR},
        {RuleSource::Country::kLatvia, IDS_VIVALDI_ADBLOCKER_COUNTRY_LV},
        {RuleSource::Country::kLithuania, IDS_VIVALDI_ADBLOCKER_COUNTRY_LT},
        {RuleSource::Country::kMorocco, IDS_VIVALDI_ADBLOCKER_COUNTRY_MA},
        {RuleSource::Country::kMoldova, IDS_VIVALDI_ADBLOCKER_COUNTRY_MD},
        {RuleSource::Country::kNepal, IDS_VIVALDI_ADBLOCKER_COUNTRY_NP},
        {RuleSource::Country::kNetherlands, IDS_VIVALDI_ADBLOCKER_COUNTRY_NL},
        {RuleSource::Country::kNorthMacedonia,
         IDS_VIVALDI_ADBLOCKER_COUNTRY_MK},
        {RuleSource::Country::kNorway, IDS_VIVALDI_ADBLOCKER_COUNTRY_NO},
        {RuleSource::Country::kPoland, IDS_VIVALDI_ADBLOCKER_COUNTRY_PL},
        {RuleSource::Country::kPortugal, IDS_VIVALDI_ADBLOCKER_COUNTRY_PT},
        {RuleSource::Country::kRussianFederation,
         IDS_VIVALDI_ADBLOCKER_COUNTRY_RU},
        {RuleSource::Country::kRomania, IDS_VIVALDI_ADBLOCKER_COUNTRY_RO},
        {RuleSource::Country::kSaudiArabia, IDS_VIVALDI_ADBLOCKER_COUNTRY_SA},
        {RuleSource::Country::kSerbia, IDS_VIVALDI_ADBLOCKER_COUNTRY_RS},
        {RuleSource::Country::kSlovakia, IDS_VIVALDI_ADBLOCKER_COUNTRY_SK},
        {RuleSource::Country::kSlovenia, IDS_VIVALDI_ADBLOCKER_COUNTRY_SI},
        {RuleSource::Country::kSpain, IDS_VIVALDI_ADBLOCKER_COUNTRY_ES},
        {RuleSource::Country::kSriLanka, IDS_VIVALDI_ADBLOCKER_COUNTRY_LK},
        {RuleSource::Country::kSwitzerland, IDS_VIVALDI_ADBLOCKER_COUNTRY_CH},
        {RuleSource::Country::kUkraine, IDS_VIVALDI_ADBLOCKER_COUNTRY_UA},
        {RuleSource::Country::kUzbekistan, IDS_VIVALDI_ADBLOCKER_COUNTRY_UZ},
        {RuleSource::Country::kTaiwan, IDS_VIVALDI_ADBLOCKER_COUNTRY_TW},
        {RuleSource::Country::kThailand, IDS_VIVALDI_ADBLOCKER_COUNTRY_TH},
        {RuleSource::Country::kTürkiye, IDS_VIVALDI_ADBLOCKER_COUNTRY_TR},
        {RuleSource::Country::kVietNam, IDS_VIVALDI_ADBLOCKER_COUNTRY_VN},
    });

bool ReplaceDownload(const base::FilePath& temp_download,
                     const base::FilePath& destination) {
  if (!base::CreateDirectoryAndGetError(destination.DirName(), nullptr))
    return false;

  return base::Move(temp_download, destination);
}

base::expected<ParseResult, RuleSource::ReadResult> ParseRules(
    const base::FilePath& source_path,
    RuleParser::RuleSourceSettingsImpl source_settings) {
  std::optional<int64_t> file_size = base::GetFileSize(source_path);

  if (!file_size) {
    return base::unexpected(RuleSource::ReadResult::kFileNotFound);
  } else if (file_size > kMaxRuleFileSize) {
    return base::unexpected(RuleSource::ReadResult::kFileTooBig);
  }

  std::variant<std::string, base::MemoryMappedFile> file_contents;
  std::string_view file_contents_view;
  if (file_size > kMemoryMapThreshold) {
    base::MemoryMappedFile& memory_mapped_contents =
        file_contents.emplace<base::MemoryMappedFile>();
    if (memory_mapped_contents.Initialize(source_path,
                                          base::MemoryMappedFile::READ_ONLY)) {
      file_contents_view = as_string_view(memory_mapped_contents.bytes());
    }
  }

  if (file_contents_view.empty()) {
    // Note that this case cannot be a result of a successful memory mapped
    // initialization over an empty file, since we specifically require the file
    // size to be over 64K
    std::string& string_contents = file_contents.emplace<std::string>();
    if (!base::ReadFileToString(source_path, &string_contents)) {
      return base::unexpected(RuleSource::ReadResult::kFileReadError);
    }
    file_contents_view = string_contents;
  }

  std::string_view trimmed_content = base::TrimWhitespaceASCII(
      file_contents_view, base::TrimPositions::TRIM_ALL);
  // Empty files or files that look like HTML are always invalid
  if (trimmed_content.empty() || !base::IsStringUTF8(trimmed_content) ||
      (trimmed_content.starts_with('<') && trimmed_content.ends_with('>'))) {
    return base::unexpected(RuleSource::ReadResult::kFileUnsupported);
  }

  ParseResult parse_result;
  JSONStringValueDeserializer serializer(trimmed_content);
  std::unique_ptr<base::Value> root(serializer.Deserialize(nullptr, nullptr));
  if (root.get()) {
    DuckDuckGoRulesParser(&parse_result).Parse(*root);
  } else {
    RulesetFileParser(&parse_result, source_settings).Parse(trimmed_content);
  }
  if (parse_result.empty()) {
    return base::unexpected(RuleSource::ReadResult::kFileUnsupported);
  }
  return parse_result;
}
}  // namespace

struct RuleSourceImpl::RulesProcessedResult {
  RulesProcessedResult() = default;
  ~RulesProcessedResult() = default;
  RulesProcessedResult(RulesProcessedResult&&) = default;
  RulesProcessedResult& operator=(RulesProcessedResult&&) = default;

  ReadResult result_type = ReadResult::kSuccess;
  std::optional<std::string> title;
  ParsedMetadata metadata;
  std::optional<std::string> checksum;
};

RuleSourceImpl::PresetDetailsImpl::PresetDetailsImpl(
    PresetDetailsParams& params)
    : id_(std::move(params.id)),
      data_(params.data),
      matches_current_locale_(params.matches_current_locale) {
  // An index must be provided.
  CHECK(data_->index);
}
RuleSourceImpl::PresetDetailsImpl::~PresetDetailsImpl() = default;

bool RuleSourceImpl::PresetDetailsImpl::HasToggleGroup() const {
  return data_->is_toggle_group;
}

std::optional<std::string> RuleSourceImpl::PresetDetailsImpl::GetDescription()
    const {
  if (data_->description) {
    return l10n_util::GetStringUTF8(*data_->description);
  }

  if (!data_->countries.empty()) {
    std::string countries;
    for (Country country : data_->countries) {
      countries +=
          l10n_util::GetStringUTF8(kCountryToCountryName.at(country)) += ", ";
    }
    /* remove the last colon and space */
    countries.pop_back();
    countries.pop_back();

    return countries;
  }

  return std::nullopt;
}

RuleSource::Countries RuleSourceImpl::PresetDetailsImpl::GetCountries() const {
  return data_->countries;
}

RuleSource::Languages RuleSourceImpl::PresetDetailsImpl::GetLanguages() const {
  return data_->languages;
}

RuleSource::Purposes RuleSourceImpl::PresetDetailsImpl::GetOtherPurposes()
    const {
  return data_->other_purposes;
}

int RuleSourceImpl::PresetDetailsImpl::GetIndex() const {
  return *data_->index;
}

std::optional<bool> RuleSourceImpl::PresetDetailsImpl::GetMatchesCurrentLocale()
    const {
  return matches_current_locale_;
}

/* static */
std::optional<RuleSourceImpl::ValidatedLocation>
RuleSourceImpl::ValidatedLocation::Create(Location location) {
  if (std::visit(absl::Overload{[](GURL url) { return (!url.is_valid()); },
                                [](base::FilePath path) {
                                  return path.empty() || !path.IsAbsolute() ||
                                         path.ReferencesParent() ||
                                         path.EndsWithSeparator();
                                }},
                 location)) {
    return std::nullopt;
  }

  return ValidatedLocation(std::move(location));
}
RuleSourceImpl::ValidatedLocation::ValidatedLocation(Location location)
    : location_(location),
      id_(std::visit(
          absl::Overload{
              [](GURL url) { return base::PersistentHash(url.spec()); },
              [](base::FilePath path) {
                return base::PersistentHash(path.AsUTF8Unsafe());
              }},
          location)) {}

RuleSourceImpl::TogglerImpl::TogglerImpl(
    base::RepeatingClosure on_updated_callback,
    SetFetchEnabledCallback set_fetch_enabled)
    : on_updated_callback_(std::move(on_updated_callback)),
      set_fetch_enabled_(std::move(set_fetch_enabled)) {}
RuleSourceImpl::TogglerImpl::~TogglerImpl() = default;

void RuleSourceImpl::TogglerImpl::RunUpdateCallback() {
  on_updated_callback_.Run();
}

void RuleSourceImpl::TogglerImpl::SetFetchEnabled(bool enabled) {
  set_fetch_enabled_.Run(enabled);
}

RuleSourceImpl::CategoryWiseTogglerImpl::CategoryWiseTogglerImpl(
    base::RepeatingClosure on_updated_callback,
    SetFetchEnabledCallback set_fetch_enabled,
    BlockingCategories enabled_for_categories,
    CategoryGroup category_group)
    : TogglerImpl(std::move(on_updated_callback), std::move(set_fetch_enabled)),
      enabled_for_categories_(enabled_for_categories),
      category_group_(category_group) {}

RuleSourceImpl::CategoryWiseTogglerImpl::~CategoryWiseTogglerImpl() = default;

void RuleSourceImpl::CategoryWiseTogglerImpl::EnableForCategory(
    BlockingCategory category) {
  if (enabled_for_categories_.Has(category) ||
      !kCategoryGroups.at(category_group_).Has(category)) {
    return;
  }

  // Don't allow enabling a list outside of its category group.
  CHECK(kCategoryGroups.at(category_group_).Has(category));

  enabled_for_categories_.Put(category);
  RunUpdateCallback();
  SetFetchEnabled(true);
}

void RuleSourceImpl::CategoryWiseTogglerImpl::DisableForCategory(
    BlockingCategory category) {
  if (!enabled_for_categories_.Has(category)) {
    return;
  }
  enabled_for_categories_.Remove(category);
  SetFetchEnabled(false);
  RunUpdateCallback();
}

BlockingCategories
RuleSourceImpl::CategoryWiseTogglerImpl::GetEnabledForCategories() const {
  return enabled_for_categories_;
}

RuleSourceImpl::GroupWiseTogglerImpl::GroupWiseTogglerImpl(
    base::RepeatingClosure on_updated_callback,
    SetFetchEnabledCallback set_fetch_enabled,
    BlockingCategories preset_toggle_group,
    bool enabled)
    : TogglerImpl(std::move(on_updated_callback), std::move(set_fetch_enabled)),
      enabled_(enabled),
      preset_toggle_group_(preset_toggle_group) {}
RuleSourceImpl::GroupWiseTogglerImpl::~GroupWiseTogglerImpl() = default;

void RuleSourceImpl::GroupWiseTogglerImpl::Enable() {
  enabled_ = true;
  RunUpdateCallback();
  SetFetchEnabled(true);
}

void RuleSourceImpl::GroupWiseTogglerImpl::Disable() {
  enabled_ = false;
  SetFetchEnabled(false);
  RunUpdateCallback();
}

BlockingCategories
RuleSourceImpl::GroupWiseTogglerImpl::GetEnabledForCategories() const {
  return enabled_ ? preset_toggle_group_ : BlockingCategories();
}

RuleSourceImpl::ValidatedLocation::~ValidatedLocation() = default;
RuleSourceImpl::ValidatedLocation::ValidatedLocation(ValidatedLocation&&) =
    default;
RuleSourceImpl::ValidatedLocation& RuleSourceImpl::ValidatedLocation::operator=(
    ValidatedLocation&&) = default;

RuleSourceImpl::TogglerTraitImpl RuleSourceImpl::MakeTogglerTraitImpl(
    RuleSourceImpl::Params& params,
    std::optional<RuleSourceImpl::PresetDetailsParams>& preset_details_params) {
  BlockingCategories group_categories = kCategoryGroups.at(
      preset_details_params ? preset_details_params->data.category_group
                            : CategoryGroup::kAdBlocking);
  params.enabled_for_categories.RetainAll(group_categories);
  if (preset_details_params && preset_details_params->data.is_toggle_group) {
    // If enabled for any category of the group, assume it should be enabled for
    // all.
    return RuleSourceImpl::TogglerTraitImpl(
        std::in_place_type<RuleSourceImpl::GroupWiseTogglerImpl>,
        base::BindRepeating(&RuleSourceImpl::RunUpdateCallback,
                            base::Unretained(this)),
        base::BindRepeating(&RuleSourceImpl::SetFetchEnabled,
                            base::Unretained(this)),
        group_categories, !params.enabled_for_categories.empty());
  } else {
    return RuleSourceImpl::TogglerTraitImpl(
        std::in_place_type<RuleSourceImpl::CategoryWiseTogglerImpl>,
        base::BindRepeating(&RuleSourceImpl::RunUpdateCallback,
                            base::Unretained(this)),
        base::BindRepeating(&RuleSourceImpl::SetFetchEnabled,
                            base::Unretained(this)),
        params.enabled_for_categories,
        preset_details_params ? preset_details_params->data.category_group
                              : CategoryGroup::kAdBlocking);
  }
}

RuleSourceImpl::RuleSourceImpl(
    const base::FilePath& profile_path,
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
    scoped_refptr<base::SequencedTaskRunner> file_task_runner,
    RulesCompiler rules_compiler,
    OnUpdatedCallback on_updated_callback,
    Params& params,
    std::optional<PresetDetailsParams> preset_details_params)
    : url_loader_factory_(std::move(url_loader_factory)),
      rules_compiler_(std::move(rules_compiler)),
      file_task_runner_(std::move(file_task_runner)),
      on_updated_callback_(on_updated_callback),
      id_(params.location.id()),
      location_(params.location.location()),
      settings_(std::move(params.settings)),
      toggler_(MakeTogglerTraitImpl(params, preset_details_params)),
      purpose_(params.purpose),
      preset_details_(preset_details_params.transform(
          [](PresetDetailsParams& preset_details) {
            return PresetDetailsImpl(preset_details);
          })),
      rules_list_checksum_(std::move(params.rules_list_checksum)),
      parsed_title_(std::move(params.parsed_title)),
      parsed_metadata_(std::move(params.parsed_metadata)),
      next_fetch_time_(params.next_fetch_time.value_or(base::Time::Now())),
      last_update_time_(std::move(params.last_update_time)),
      last_download_result_(std::move(params.last_download_result)),
      last_read_result_(std::move(params.last_read_result)),
      compiled_rules_path_(profile_path.Append(GetAdBlockerFolderName())
                               .AppendASCII(base::NumberToString(id_))) {
  if (std::holds_alternative<GURL>(location_)) {
    download_path_ = profile_path.Append(GetAdBlockerFolderName())
                         .AppendASCII(base::NumberToString(id_) +
                                      std::string(kDownloadedSuffix));
  }

  StartUpdateTimer();
}

RuleSourceImpl::~RuleSourceImpl() = default;

void RuleSourceImpl::Recompile() {
  needs_recompile_ = true;
  Fetch();
}

void RuleSourceImpl::Cleanup() {
  // Even if a fetch is ongoing, this will be queued after tasks currently on
  // the file thread that may be creating related files, so those files will be
  // deleted. So long as this object is deleted immediately after Clear(), the
  // rest of the fetch will be unable to proceed and no more file will be
  // recreated.

  file_task_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(base::GetDeleteFileCallback(compiled_rules_path_)));
  if (download_path_) {
    file_task_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(base::GetDeleteFileCallback(*download_path_)));
  }
}

void RuleSourceImpl::Fetch() {
  if (!update_timer_.IsRunning())
    return;

  update_timer_.FireNow();
}

uint32_t RuleSourceImpl::GetId() const {
  return id_;
}

const RuleSourceImpl::Location& RuleSourceImpl::GetLocation() const {
  return location_;
}

std::string RuleSourceImpl::GetPrintableSourceLocation() const {
  return std::visit(
      absl::Overload{[](GURL url) { return url.spec(); },
                     [](base::FilePath path) { return path.AsUTF8Unsafe(); }},
      location_);
}

const RuleSourceSettings& RuleSourceImpl::GetSettings() const {
  return settings_.public_settings;
}

void RuleSourceImpl::UpdateSettings(RuleSourceSettings settings) {
  settings_.public_settings = std::move(settings);
  RunUpdateCallback();
  Recompile();
}

RuleSource::TogglerTrait RuleSourceImpl::GetTogglerTrait() {
  return std::visit([](auto& t) { return TogglerTrait(&t); }, toggler_);
}

BlockingCategories RuleSourceImpl::GetEnabledForCategories() const {
  return std::visit(
      [](const TogglerImpl& toggler) {
        return toggler.GetEnabledForCategories();
      },
      toggler_);
}

void RuleSourceImpl::SetPurpose(Purpose purpose) {
  if (preset_details_) {
    return;
  }

  // This purpose can only be used by presets.
  CHECK(purpose != Purpose::kPartners);

  purpose_ = purpose;
  RunUpdateCallback();
}

RuleSource::Purpose RuleSourceImpl::GetPurpose() const {
  if (preset_details_) {
    return preset_details_->data().main_purpose;
  }

  return purpose_;
}

std::string RuleSourceImpl::GetTitle() const {
  std::string title;
  if (parsed_title_) {
    return *parsed_title_;
  } else if (preset_details_) {
    return std::string(preset_details_->data().fallback_title);
  } else {
    return GetPrintableSourceLocation();
  }
}

const std::optional<ParsedMetadata>& RuleSourceImpl::GetParsedMetadata() const {
  return parsed_metadata_;
}

const RuleSource::PresetDetails* RuleSourceImpl::GetPresetDetails() const {
  return preset_details_ ? &*preset_details_ : nullptr;
}

CategoryGroup RuleSourceImpl::GetCategoryGroup() const {
  if (preset_details_) {
    return preset_details_->data().category_group;
  }
  return CategoryGroup::kAdBlocking;
}

std::optional<base::Time> RuleSourceImpl::GetLastUpdateTime() const {
  return last_update_time_;
}

std::optional<RuleSourceImpl::DownloadResult>
RuleSourceImpl::GetDownloadResult() const {
  return last_download_result_;
}

std::optional<RuleSourceImpl::ReadResult> RuleSourceImpl::GetReadResult()
    const {
  return last_read_result_;
}

RuleSource::ErrorLevel RuleSourceImpl::GetErrorLevel() const {
  std::optional<RuleSourceImpl::DownloadResult> download_result =
      GetDownloadResult();
  if (GetEnabledForCategories().empty()) {
    return ErrorLevel::kNoError;
  }

  std::optional<RuleSourceImpl::ReadResult> read_result = GetReadResult();

  if (!read_result) {
    if (!download_result || *download_result == DownloadResult::kSuccess) {
      return ErrorLevel::kNotice;
    }
    return ErrorLevel::kError;
  }

  if (*read_result == ReadResult::kSuccess) {
    // Empty Download result means this is a local file.
    if (!download_result || *download_result == DownloadResult::kSuccess) {
      return ErrorLevel::kNoError;
    }
    return ErrorLevel::kWarning;
  }

  if (*read_result == ReadResult::kFileUnsupported ||
      *read_result == ReadResult::kFileTooBig) {
    return ErrorLevel::kWarning;
  }

  return ErrorLevel::kError;
}

bool RuleSourceImpl::IsFetching() const {
  return is_fetching_;
}

void RuleSourceImpl::StartUpdateTimer() {
  if (GetEnabledForCategories().empty() && parsed_metadata_) {
    // Don't fetch the rule source if it's not used, and we already got its
    // metadata.
    return;
  }

  update_timer_.Start(
      FROM_HERE, next_fetch_time_ - base::Time::Now(),
      base::BindOnce(&RuleSourceImpl::DoFetch, base::Unretained(this)));
}

void RuleSourceImpl::DoFetch() {
  is_fetching_ = true;

  RunUpdateCallback();
  std::visit(absl::Overload{
                 [&](GURL) { DownloadRules(); },
                 [&](base::FilePath path) { ReadRulesFromFile(false, path); }},
             location_);
}

void RuleSourceImpl::DownloadRules() {
  auto resource_request = std::make_unique<network::ResourceRequest>();
  resource_request->url = std::get<GURL>(location_);
  resource_request->method = "GET";
  resource_request->load_flags = net::LOAD_BYPASS_CACHE;
  resource_request->credentials_mode = network::mojom::CredentialsMode::kOmit;

  // See
  // https://chromium.googlesource.com/chromium/src/+/lkgr/docs/network_traffic_annotations.md
  net::NetworkTrafficAnnotationTag traffic_annotation =
      net::DefineNetworkTrafficAnnotation("vivaldi_adblock_rules", R"(
        semantics {
          sender: "Vivaldi Adblock Rules"
          description: "Download new or updated rules in the EasyList/AdBlock format."
          trigger: "Triggered when a new list is added or when an existing list is about to be out of date."
          data: "Adblock filter list in one of the Adblock format variants"
          destination: OTHER
        }
        policy {
          cookies_allowed: NO
          setting:
            "You can enable or disable this feature via the ad blcoker settings."
          chrome_policy {
            }
          }
        })");

  auto url_loader = network::SimpleURLLoader::Create(
      std::move(resource_request), traffic_annotation);

  url_loader->SetRetryOptions(
      2, network::SimpleURLLoader::RETRY_ON_NETWORK_CHANGE);

  auto url_loader_ptr = url_loader.get();
  url_loader_ptr->DownloadToTempFile(
      url_loader_factory_.get(),
      base::BindOnce(&RuleSourceImpl::OnRulesDownloaded,
                     weak_factory_.GetWeakPtr(), std::move(url_loader)),
      kMaxRuleFileSize);
}

void RuleSourceImpl::OnRulesDownloaded(
    std::unique_ptr<network::SimpleURLLoader> url_loader,
    base::FilePath file) {
  if (file.empty()) {
    if (url_loader->NetError() == net::ERR_INSUFFICIENT_RESOURCES) {
      last_download_result_ = DownloadResult::kSuccess;
      RulesProcessedResult too_big_results;
      too_big_results.result_type = ReadResult::kFileTooBig;
      OnRulesProcessed(false, std::move(too_big_results));
    } else {
      last_download_result_ = DownloadResult::kDownloadFailed;
      LOG(WARNING) << "Downloading rule source:" << std::get<GURL>(location_)
                   << " failed with error " << url_loader->NetError();
    }

    is_fetching_ = false;
    UpdateNextFetchTimeAfterFailure();
    RunUpdateCallback();

    if (needs_recompile_ && last_read_result_ == ReadResult::kSuccess) {
      ReadRulesFromFile(true, *download_path_);
    }
    return;
  }

  file_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&ReplaceDownload, std::move(file), *download_path_),
      base::BindOnce(&RuleSourceImpl::OnDownloadReplaced,
                     weak_factory_.GetWeakPtr()));
}

void RuleSourceImpl::OnDownloadReplaced(bool success) {
  last_download_result_ =
      success ? DownloadResult::kSuccess : DownloadResult::kReplaceFailed;
  RunUpdateCallback();
  if (!success) {
    LOG(ERROR) << "Failed to replace rule source file:" << *download_path_;
    UpdateNextFetchTimeAfterFailure();
    return;
  }
  ReadRulesFromFile(false, *download_path_);
}

void RuleSourceImpl::ReadRulesFromFile(bool from_previous_download,
                                       const base::FilePath& file) {
  file_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&RuleSourceImpl::ProcessRules, file, compiled_rules_path_,
                     rules_compiler_, settings_),
      base::BindOnce(&RuleSourceImpl::OnRulesProcessed,
                     weak_factory_.GetWeakPtr(), from_previous_download));
}

void RuleSourceImpl::OnRulesProcessed(bool from_previous_download,
                                      RulesProcessedResult result) {
  needs_recompile_ = false;

  last_read_result_ = result.result_type;
  is_fetching_ = false;
  bool read_success = last_read_result_ == ReadResult::kSuccess;

  if (read_success) {
    CHECK(result.checksum);
    parsed_title_ = result.title;
    parsed_metadata_ = result.metadata;
    rules_list_checksum_ = result.checksum;
    last_update_time_ = base::Time::Now();
  }

  // If we are recompiling from a previous download, there was a download
  // failure. Set the next update time accordingly.
  if (!read_success || from_previous_download) {
    UpdateNextFetchTimeAfterFailure();
  } else {
    UpdateNextFetchTime();
  }
  RunUpdateCallback();
}

RuleSourceImpl::RulesProcessedResult RuleSourceImpl::ProcessRules(
    const base::FilePath& source_path,
    const base::FilePath& output_path,
    RulesCompiler rules_compiler,
    RuleParser::RuleSourceSettingsImpl source_settings) {
  base::expected<ParseResult, RuleSource::ReadResult> parse_result =
      ParseRules(source_path, source_settings);
  RulesProcessedResult process_result;

  if (parse_result) {
    process_result.title = parse_result->title;
    process_result.metadata = parse_result->metadata;
    process_result.result_type = ReadResult::kSuccess;
  } else {
    process_result.result_type = parse_result.error();
  }

  if (process_result.result_type != ReadResult::kSuccess) {
    return process_result;
  }

  CHECK(parse_result);
  process_result.checksum =
      rules_compiler.Run(*parse_result, source_settings, output_path);

  if (!process_result.checksum) {
    process_result.result_type = ReadResult::kFailedSavingParsedRules;
  }

  return process_result;
}

void RuleSourceImpl::UpdateNextFetchTime() {
  CHECK(last_update_time_);
  CHECK(parsed_metadata_);
  next_fetch_time_ = *last_update_time_ +
                     std::min(std::max(parsed_metadata_->expires.value_or(
                                           kDefaultTimeBetweenUpdates),
                                       kMinTimeBetweenUpdates),
                              kMaxTimeBetweenUpdates) +
                     base::RandDouble() * kUpdateTimeJitter;
  StartUpdateTimer();
}

void RuleSourceImpl::UpdateNextFetchTimeAfterFailure() {
  next_fetch_time_ = base::Time::Now() + kMinTimeBetweenUpdates +
                     base::RandDouble() * kUpdateTimeJitter;
  StartUpdateTimer();
}

void RuleSourceImpl::RunUpdateCallback() {
  on_updated_callback_.Run(*this);
}

void RuleSourceImpl::SetFetchEnabled(bool enabled) {
  if (!enabled) {
    update_timer_.Stop();
  } else if (!update_timer_.IsRunning() && !is_fetching_) {
    // Fetching was disabled. Reactivate it.
    StartUpdateTimer();
  }
}
}  // namespace adblock_filter
