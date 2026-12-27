// Copyright (c) 2022 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/core/adblock_rule_manager_impl.h"

#include <utility>

#include "base/apple//backup_util.h"
#include "base/containers/fixed_flat_map.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "base/strings/utf_string_conversions.h"
#include "components/ad_blocker/core/adblock_rule_source_impl.h"
#include "components/ad_blocker/core/parser/adblock_rule_parser.h"
#include "components/ad_blocker/core/types.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "components/country_codes/country_codes.h"
#include "net/base/url_util.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"
#include "ui/base/l10n/l10n_util.h"
#include "vivaldi/app/grit/vivaldi_native_strings.h"

#if BUILDFLAG(IS_APPLE)
#include "base/files/file_util.h"
#include "components/ad_blocker/core/utils.h"
#endif  // BUILDFLAG(IS_APPLE)

namespace adblock_filter {
namespace {

constexpr base::TimeDelta kTemporaryOverrideDelay = base::Minutes(2);

constexpr size_t kMaxBlockingLevelNameCharacters = 30;

struct PresetInfo {
  std::string_view url;
  RuleParser::RuleSourceSettingsImpl initial_settings = {};
  BlockingCategories initial_enabled_categories;
  bool initial_enabled_toggle_group = false;
  RuleSourceImpl::PresetData source_details;
};

struct NameAndDescription {
  int name;
  int description;
};

constexpr BlockingCategoryArray<std::optional<NameAndDescription>>
    kDefaultBlockingCategoriesNamesAndDescriptions(
        NameAndDescription{.name = 0, .description = 0},
        NameAndDescription{.name = 0, .description = 0},
        NameAndDescription{
            .name = IDS_VIVALDI_ADBLOCKER_ADBLOCK_LEVEL_1_NAME,
            .description = IDS_VIVALDI_ADBLOCKER_ADBLOCK_LEVEL_1_DESCRIPTION},
        NameAndDescription{
            .name = IDS_VIVALDI_ADBLOCKER_ADBLOCK_LEVEL_2_NAME,
            .description = IDS_VIVALDI_ADBLOCKER_ADBLOCK_LEVEL_2_DESCRIPTION},
        NameAndDescription{
            .name = IDS_VIVALDI_ADBLOCKER_ADBLOCK_LEVEL_3_NAME,
            .description = IDS_VIVALDI_ADBLOCKER_ADBLOCK_LEVEL_3_DESCRIPTION});

constexpr BlockingCategories kLightOnly = {BlockingCategory::kAdBlocking1};
constexpr BlockingCategories kAllDefaultCategories = {
    BlockingCategory::kAdBlocking1, BlockingCategory::kAdBlocking2,
    BlockingCategory::kAdBlocking3};
constexpr BlockingCategories kNormalAndStrict = {
    BlockingCategory::kAdBlocking2, BlockingCategory::kAdBlocking3};
constexpr BlockingCategories kStrictOnly = {BlockingCategory::kAdBlocking3};

constexpr std::string_view kVivaldiPresetUrlHost = "downloads.vivaldi.com";

constexpr std::string_view kWWWPrefix = "www.";

constexpr std::string_view kPartnerListUUID =
    "9c67efc8-09e5-4e70-b525-fb8c147fb2c2";
constexpr std::string_view kDDGOldURL =
    "https://downloads.vivaldi.com/ddg/tds-v2-current.json";
constexpr std::string_view kDDGTrackerRadarUUID =
    "bb9915f1-2e78-4fa2-9c84-b5022e7b0b09";
constexpr std::string_view kEasyListUUID =
    "8bef4dce-11b7-4452-8055-80eae7939dfb";
constexpr std::string_view kABPAntiCVUUID =
    "3b9a77ec-f9cc-4626-ace3-bd2e2d679d4c";
constexpr std::string_view kAntiAdblockUUID =
    "bbf1b5e9-5adf-4b83-abaf-88adc681dcdf";

// Removing a preset from this list will also cause the list to be removed for
// the user. We used to have a system that could either keep the list if enabled
// or always remove the list at our discretion, but we never had a situation
// where it made sense to allow the user to keep the list.
constexpr auto kPresetSources = base::MakeFixedFlatMap<std::string_view,
                                                       PresetInfo>({
    /* == Internal sources == */
    // Annoyances
    {"e8df32ce-6190-4aa2-b341-6dc1c6a0e638",
     {.url =
          "https://downloads.vivaldi.com/lists/vivaldi/blocklist-current.txt",
      .initial_enabled_categories = kInternalCategories,
      .source_details = {.fallback_title = "Vivaldi Blocklist",
                         .main_purpose = RuleSource::Purpose::kAnnoyances,
                         .index = __LINE__,
                         .category_group = CategoryGroup::kInternal}}},

    /* == Ad blocking sources == */
    // Partners
    {kPartnerListUUID,
     {.url = "https://downloads.vivaldi.com/lists/vivaldi/partners-current.txt",
      .initial_settings = {.allow_attribution_tracker_rules = true},
      .initial_enabled_toggle_group = true,
      .source_details = {.fallback_title =
                             "Allow ads from our partners (support Vivaldi)",
                         .description =
                             IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_PARTNER,
                         .main_purpose = RuleSource::Purpose::kPartners,
                         .is_toggle_group = true,
                         .index = __LINE__}}},

    // Privacy
    {"18d85f61-147a-4aa6-aa6d-607f5ef79eef",
     {.url = "https://downloads.vivaldi.com/easylist/"
             "easyprivacy-current.txt",
      .initial_enabled_categories = kNormalAndStrict,
      .source_details = {.fallback_title = "EasyPrivacy",
                         .description =
                             IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_EASYPRIVACY,
                         .main_purpose = RuleSource::Purpose::kPrivacy,
                         .index = __LINE__}}},
    {kDDGTrackerRadarUUID,
     {.url = "https://downloads.vivaldi.com/ddg/tds-v6-current.json",
      .initial_enabled_categories = kLightOnly,
      .source_details = {.fallback_title = "DuckDuckGo Tracker Radar",
                         .description =
                             IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_DUCKDUCKGO,
                         .main_purpose = RuleSource::Purpose::kPrivacy,
                         .index = __LINE__}}},
    {"54f93438-db47-4d21-a9e2-ee4b47b5d1af",
     {.url = "https://downloads.vivaldi.com/lists/fanboy/"
             "fanboy-antifacebook-current.txt",
      .source_details = {.fallback_title = "Anti-Facebook List",
                         .description =
                             IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_ANTI_FACEBOOK,
                         .main_purpose = RuleSource::Purpose::kPrivacy,
                         .index = __LINE__}}},

    // Ads
    {kEasyListUUID,
     {.url = "https://downloads.vivaldi.com/easylist/easylist-current.txt",
      .initial_enabled_categories = kNormalAndStrict,
      .source_details = {.fallback_title = "EasyList",
                         .description =
                             IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_EASYLIST,
                         .main_purpose = RuleSource::Purpose::kAds,
                         .index = __LINE__}}},
    {kABPAntiCVUUID,
     {.url = "https://downloads.vivaldi.com/lists/abp/"
             "abp-filters-anti-cv-current.txt",
      .initial_settings = {.public_settings = {.allow_abp_snippets = true}},
      .initial_enabled_categories = kNormalAndStrict,
      .source_details = {.fallback_title = "ABP filters",
                         .description =
                             IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_ABP_ANTICV,
                         .main_purpose = RuleSource::Purpose::kAds,
                         .index = __LINE__}}},
    {kAntiAdblockUUID,
     {.url = "https://downloads.vivaldi.com/lists/abp/"
             "antiadblockfilters-current.txt",
      .initial_settings = {.public_settings = {.allow_abp_snippets = true}},
      .initial_enabled_categories = kNormalAndStrict,
      .source_details = {.fallback_title = "Adblock Warning Removal List",
                         .description =
                             IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_ANTIADBLOCK,
                         .main_purpose = RuleSource::Purpose::kAds,
                         .index = __LINE__}}},
    {"9c486dda-1589-4886-a40c-1be6484eb43d",
     {.url = "https://downloads.vivaldi.com/lists/hosts/peter-lowe-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title =
                             "Peter Lowe’s Ad and tracking server list",
                         .description =
                             IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_PETER_LOWE,
                         .main_purpose = RuleSource::Purpose::kAds,
                         .other_purposes = {RuleSource::Purpose::kSecurity,
                                            RuleSource::Purpose::kPrivacy},
                         .index = __LINE__}}},

    // Cookies
    {"78610306-e2ab-4147-9a10-fb6072e6675e",
     {.url = "https://downloads.vivaldi.com/lists/fanboy/"
             "fanboy-cookiemonster-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details =
          {.fallback_title = "Easylist Cookie List",
           .description =
               IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_EASYLIST_COOKIELIST,
           .main_purpose = RuleSource::Purpose::kCookies,
           .other_purposes = {RuleSource::Purpose::kAnnoyances},
           .index = __LINE__}}},

    // Social widgets
    {"c321fb8b-a472-43bd-9e68-37150a4f6a21",
     {.url = "https://downloads.vivaldi.com/lists/fanboy/"
             "fanboy-social-current.txt",
      .initial_enabled_categories = kAllDefaultCategories,
      .source_details =
          {.fallback_title = "Fanboy's Social Blocking List",
           .description = IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_FANBOY_SOCIAL,
           .main_purpose = RuleSource::Purpose::kSocialWidgets,
           .other_purposes = {RuleSource::Purpose::kSocialWidgets},
           .index = __LINE__}}},

    // Annoyances
    {"269f589f-0a17-4158-a961-ee5252120dad",
     {.url = "https://downloads.vivaldi.com/lists/fanboy/"
             "fanboy-annoyance-current.txt",
      .source_details =
          {.fallback_title = "Fanboy's Annoyance List",
           .description = IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_FANBOY_ANNOYANCE,
           .main_purpose = RuleSource::Purpose::kAnnoyances,
           .index = __LINE__}}},
    {"76b2c52d-a76f-465f-8354-793cda2f9ea7",
     {.url = "https://downloads.vivaldi.com/lists/fanboy/"
             "easylist-chat-current.txt",
      .source_details =
          {.fallback_title = "EasyList – Chat Widgets",
           .description =
               IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_EASYLIST_CHAT_WIDGET,
           .main_purpose = RuleSource::Purpose::kAnnoyances,
           .index = __LINE__}}},
    {"28455820-29e0-472f-8ffa-e5744dfaa0fe",
     {.url = "https://downloads.vivaldi.com/lists/fanboy/"
             "fanboy-notifications-current.txt",
      .source_details =
          {.fallback_title = "Fanboy's Notifications Blocking List",
           .description =
               IDS_VIVALDI_ADBLOCKER_LIST_COMMENT_FANBOY_NOTIFICATION,
           .main_purpose = RuleSource::Purpose::kAnnoyances,
           .index = __LINE__}}},

    // Localized
    {"01b357a7-eddb-4dce-9c3f-4e90099bbfcd",
     {.url =
          "https://downloads.vivaldi.com/lists/regional/liste_ar-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Liste AR",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kAlgeria,
                                       RuleSource::Country::kEgypt,
                                       RuleSource::Country::kMorocco,
                                       RuleSource::Country::kSaudiArabia},
                         .languages = {RuleSource::Language::kArabic,
                                       RuleSource::Language::kKabyle},
                         .index = __LINE__}}},
    {"e5d554e9-8249-47c1-abf8-004cd29f4172",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "adblock_bg-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Bulgarian adblock list",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kBulgaria},
                         .languages = {RuleSource::Language::kBulgarian,
                                       RuleSource::Language::kMacedonian},
                         .index = __LINE__}}},
    {"5c9b517d-5182-401a-aee6-ae32414ca708",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylistczechandslovak-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title =
                             "Easylist Czech and Slovak filter list",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kCzechia,
                                       RuleSource::Country::kSlovakia},
                         .languages = {RuleSource::Language::kCzech,
                                       RuleSource::Language::kSlovak},
                         .index = __LINE__}}},
    {"933d897d-cb29-4282-a4f9-2451d83d1885",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylistgermany-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "EasyList Germany",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kGermany,
                                       RuleSource::Country::kAustria,
                                       RuleSource::Country::kSwitzerland},
                         .languages = {RuleSource::Language::kGerman,
                                       RuleSource::Language::kLowerSorbian,
                                       RuleSource::Language::kUpperSorbian,
                                       RuleSource::Language::kLuxembourgish,
                                       RuleSource::Language::kRomansh},
                         .index = __LINE__}}},
    {"288bb849-ca3b-4a6c-8c26-8f0f41e88af7",
     {.url = "https://downloads.vivaldi.com/lists/regional/ubo-et-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Estonian list for ad blockers",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kEstonia},
                         .languages = {RuleSource::Language::kEstonian},
                         .index = __LINE__}}},
    {"c43fb9ca-bf75-4f07-ad52-1c79cd67a454",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "Finland_adb-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Finnish adblock list",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kFinland},
                         .languages = {RuleSource::Language::kFinnish},
                         .index = __LINE__}}},
    {"9cc5cd12-945e-4948-8ae4-266a21c9165c",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "void-gr-filters-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Greek AdBlock Filter",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kGreece,
                                       RuleSource::Country::kCyprus},
                         .languages = {RuleSource::Language::kGreek},
                         .index = __LINE__}}},
    {"dc538eac-57a7-42d5-ac12-34c810440d2b",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "SerboCroatianList-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title =
                             "🏀 Dandelion Sprout's Serbo-Croatian filters",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kSerbia,
                                       RuleSource::Country::kCroatia},
                         .languages = {RuleSource::Language::kBosnian,
                                       RuleSource::Language::kCroatian,
                                       RuleSource::Language::kSerbian},
                         .index = __LINE__}}},
    {"5ec4c886-a4b7-4fd4-9654-a7a138bf74bf",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "hufilter-abp-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Hufilter for ABP",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kHungary},
                         .languages = {RuleSource::Language::kHungarian},
                         .index = __LINE__}}},
    {"f7bc721e-5cd1-440c-8036-50813c063929",
     {.url = "https://downloads.vivaldi.com/lists/regional/abpindo-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "ABPindo",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kIndonesia},
                         .languages = {RuleSource::Language::kIndonesian,
                                       RuleSource::Language::kMalay},
                         .index = __LINE__}}},
    {"98ed727f-d9c0-4bc6-bded-19b14b52d167",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "indianlist-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details =
          {.fallback_title = "IndianList",
           .main_purpose = RuleSource::Purpose::kAds,
           .countries = {RuleSource::Country::kIndia,
                         RuleSource::Country::kSriLanka,
                         RuleSource::Country::kNepal},
           .languages =
               {RuleSource::Language::kAssamese, RuleSource::Language::kBengali,
                RuleSource::Language::kGujarati, RuleSource::Language::kHindi,
                RuleSource::Language::kKannada,
                RuleSource::Language::kMalayalam,
                RuleSource::Language::kMarathi, RuleSource::Language::kNepali,
                RuleSource::Language::kPunjabi, RuleSource::Language::kSantali,
                RuleSource::Language::kSinhala, RuleSource::Language::kTamil,
                RuleSource::Language::kTelugu},
           .index = __LINE__}}},
    {"6c0eaf49-e65d-4c19-91f3-2c6ac143ea27",
     {.url = "https://downloads.vivaldi.com/lists/regional/is-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Icelandic List",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kIceland},
                         .languages = {RuleSource::Language::kIcelandic},
                         .index = __LINE__}}},
    {"22263ec8-d105-418a-a187-36f5c9808dcf",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "EasyListHebrew-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "EasyList Hebrew",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kIsrael},
                         .languages = {RuleSource::Language::kHebrew},
                         .index = __LINE__}}},
    {"364fff45-270d-4a62-a449-982856057678",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylistitaly-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "EasyList Italy",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kItaly},
                         .languages = {RuleSource::Language::kFriulian,
                                       RuleSource::Language::kItalian,
                                       RuleSource::Language::kLigurian,
                                       RuleSource::Language::kSardinian},
                         .index = __LINE__}}},
    {"4f1dbb65-d152-46c8-81db-b5f2cd6d66d5",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylistlithuania-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "EasyList Lithuania",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kLithuania},
                         .languages = {RuleSource::Language::kLithuanian},
                         .index = __LINE__}}},
    {"1810bcfd-dad7-4c42-82bb-0fc33ebe7892",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "latvian-list-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Latvian List",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kLatvia},
                         .languages = {RuleSource::Language::kLatvian},
                         .index = __LINE__}}},
    {"bc263934-ec94-4f2f-a2d7-f85facbae1f8",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "Macedonian-adBlock-Filters-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Macedonian adBlock Filters",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kNorthMacedonia},
                         .languages = {RuleSource::Language::kMacedonian},
                         .index = __LINE__}}},
    {"a93efa90-ebea-4df2-a1a4-972445bc6d0f",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "NorwegianList-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details =
          {.fallback_title =
               "🏔️ Dandelion Sprouts nordiske filtre for ryddigere nettsider",
           .main_purpose = RuleSource::Purpose::kAds,
           .countries = {RuleSource::Country::kNorway,
                         RuleSource::Country::kDenmark,
                         RuleSource::Country::kIceland},
           .languages = {RuleSource::Language::kNorwegianBokmål,
                         RuleSource::Language::kNorwegianNynorsk,
                         RuleSource::Language::kDanish,
                         RuleSource::Language::kIcelandic},
           .index = __LINE__}}},
    {"c6a960c2-8397-4d34-8905-ea603b0fa029",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "domains_ublock-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "CERT.PL's Warning List",
                         .main_purpose = RuleSource::Purpose::kSecurity,
                         .countries = {RuleSource::Country::kPoland},
                         .languages = {RuleSource::Language::kPolish,
                                       RuleSource::Language::kSilesian},
                         .index = __LINE__}}},
    {"3eae7230-473c-4ccd-a15f-f08e4bb86f71",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylistspanish-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details =
          {.fallback_title = "EasyList Spanish",
           .main_purpose = RuleSource::Purpose::kAds,
           .countries = {RuleSource::Country::kSpain,
                         RuleSource::Country::kArgentina,
                         RuleSource::Country::kColombia},
           .languages =
               {RuleSource::Language::kAragonese,
                RuleSource::Language::kAsturian, RuleSource::Language::kCatalan,
                RuleSource::Language::kCakchiquel,
                RuleSource::Language::kSpanish, RuleSource::Language::kBasque,
                RuleSource::Language::kGalician, RuleSource::Language::kGuarani,
                RuleSource::Language::kChicahuaxtlaTriqui,
                RuleSource::Language::kCuscoQuechua},
           .index = __LINE__}}},
    {"4e999839-0afd-41fa-9fe1-7d8675e582f2",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "slovenian-list-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Slovenian List",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kSlovenia},
                         .languages = {RuleSource::Language::kSlovenian},
                         .index = __LINE__}}},
    {"143c1363-fe47-499c-8f89-2ea47e209949",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylist-thailand-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "EasyList Thailand",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kThailand},
                         .languages = {RuleSource::Language::kThai},
                         .index = __LINE__}}},
    {"092a3a7f-b452-47e2-bbd7-b61e902ad0fd",
     {.url = "https://downloads.vivaldi.com/lists/regional/abpvn-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "ABPVN List",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kVietNam},
                         .languages = {RuleSource::Language::kVietnamese},
                         .index = __LINE__}}},
    {"439f5af1-9c74-4606-9b9e-b46863ac611c",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylistchina-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "EasyList China",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kChina,
                                       RuleSource::Country::kTaiwan},
                         .languages = {RuleSource::Language::kChinese,
                                       RuleSource::Language::kUighur},
                         .index = __LINE__}}},
    {"acf379b6-2c46-4802-88c9-6dd46bedfb32",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylistdutch-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "EasyList Dutch",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kNetherlands,
                                       RuleSource::Country::kBelgium},
                         .languages = {RuleSource::Language::kDutch,
                                       RuleSource::Language::kAfrikaans,
                                       RuleSource::Language::kWesternFrisian},
                         .index = __LINE__}}},
    {"ef6d3c42-e166-4901-9b03-58f124fbebf3",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylistpolish-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "EasyList Polish",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kPoland},
                         .languages = {RuleSource::Language::kPolish,
                                       RuleSource::Language::kSilesian},
                         .index = __LINE__}}},
    {"b1d9732d-c0f3-4c74-8596-e1518b42b356",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "easylistportuguese-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "EasyList Portuguese",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kPortugal,
                                       RuleSource::Country::kBrazil},
                         .languages = {RuleSource::Language::kPortuguese},
                         .index = __LINE__}}},
    {"629f497d-0660-4b7d-8c82-afaf89345681",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "koreanlist-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "KoreanList",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kKorea},
                         .languages = {RuleSource::Language::kKorean},
                         .index = __LINE__}}},
    {"9be6251e-631e-4177-abec-d5dbef6be4f7",
     {.url =
          "https://downloads.vivaldi.com/lists/regional/liste_fr-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Liste FR",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kFrance,
                                       RuleSource::Country::kCanada},
                         .languages = {RuleSource::Language::kBreton,
                                       RuleSource::Language::kFrench,
                                       RuleSource::Language::kLuxembourgish,
                                       RuleSource::Language::kOccitan},
                         .index = __LINE__}}},
    {"434d57a1-51ac-480f-a5af-cc1c127f0313",
     {.url = "https://downloads.vivaldi.com/lists/regional/rolist-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "ROLIST - Romanian Adblock List",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kRomania,
                                       RuleSource::Country::kMoldova},
                         .languages = {RuleSource::Language::kRomanian},
                         .index = __LINE__}}},
    {"a3d2a41d-6659-4465-9819-ba8317185118",
     {.url = "https://downloads.vivaldi.com/lists/abp/ruadlist-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "RU, UA, UZ, KZ",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kRussianFederation,
                                       RuleSource::Country::kUkraine,
                                       RuleSource::Country::kUzbekistan,
                                       RuleSource::Country::kKazakhstan},
                         .languages = {RuleSource::Language::kBelarusian,
                                       RuleSource::Language::kKazak,
                                       RuleSource::Language::kRussian,
                                       RuleSource::Language::kTatar,
                                       RuleSource::Language::kUkrainian,
                                       RuleSource::Language::kUzbek},
                         .index = __LINE__}}},
    {"923b5982-519e-4c7f-9854-3bd354b368b8",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "cjx-annoyance-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "CJX's Annoyance List",
                         .main_purpose = RuleSource::Purpose::kAnnoyances,
                         .countries = {RuleSource::Country::kChina,
                                       RuleSource::Country::kTaiwan},
                         .languages = {RuleSource::Language::kChinese,
                                       RuleSource::Language::kUighur},
                         .index = __LINE__}}},
    {"53e46eb7-be5f-41b7-994c-d3155fc2025e",
     {.url = "https://downloads.vivaldi.com/lists/regional/filtri-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "NoAds X Files",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kItaly},
                         .languages = {RuleSource::Language::kFriulian,
                                       RuleSource::Language::kItalian,
                                       RuleSource::Language::kLigurian,
                                       RuleSource::Language::kSardinian},
                         .index = __LINE__}}},
    {"aa16a0f8-9ecf-40c1-9062-d72c153145af",
     {.url =
          "https://downloads.vivaldi.com/lists/regional/youslist-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "YousList",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kKorea},
                         .languages = {RuleSource::Language::kKorean},
                         .index = __LINE__}}},
    {"c29c4544-679b-4335-94f2-b27c7d099803",
     {.url = "https://downloads.vivaldi.com/lists/regional/"
             "fanboy-turkish-current.txt",
      .initial_enabled_categories = kStrictOnly,
      .source_details = {.fallback_title = "Fanboy's Turkish",
                         .main_purpose = RuleSource::Purpose::kAds,
                         .countries = {RuleSource::Country::kTürkiye},
                         .languages = {RuleSource::Language::kTurkish},
                         .index = __LINE__}}},
});

bool IsValidDomain(std::string_view domain) {
  url::CanonHostInfo host_info;
  std::string canonicalized = net::CanonicalizeHost(domain, &host_info);
  return net::IsCanonicalizedHostCompliant(canonicalized);
}

std::optional<bool> PresetMatchesCurrentLocale(
    const RuleSourceImpl::PresetData& preset_data,
    const std::string_view locale) {
  if (preset_data.languages.empty() && preset_data.countries.empty()) {
    return std::nullopt;
  }
  auto matches_language = [&locale](RuleSource::Language language) {
    std::string_view lang_code =
        RuleSource::kLanguageToLanguageCode.at(language);
    return locale == lang_code || (locale.starts_with(lang_code) &&
                                   locale.at(lang_code.size()) == '-');
  };

  auto matches_country = [&locale](RuleSource::Country country) {
    std::string_view country_code =
        RuleSource::kCountryToCountryCode.at(country);
    return country_codes::GetCurrentCountryID().CountryCode() == country_code ||
           locale == country_code ||
           (locale.ends_with(country_code) &&
            locale.at(locale.size() - (country_code.size() + 1)) == '-');
  };

  return std::ranges::any_of(preset_data.languages, matches_language) ||
         std::ranges::any_of(preset_data.countries, matches_country);
}

bool ProcessDomainForOverride(std::string_view domain,
                              bool is_deletion,
                              base::FunctionRef<void(std::string)> callback) {
  if (domain.empty()) {
    return is_deletion;
  }

  if (!is_deletion && !IsValidDomain(domain)) {
    return false;
  }

  if (domain.starts_with(kWWWPrefix)) {
    if (is_deletion) {
      callback(std::string(domain));
    }
    domain.remove_prefix(kWWWPrefix.length());
  }

  callback(std::string(domain));
  return true;
}
}  // namespace

RuleManagerImpl::RuleManagerImpl(
    scoped_refptr<base::SequencedTaskRunner> file_task_runner,
    const base::FilePath& profile_path,
    scoped_refptr<network::SharedURLLoaderFactory> url_loader_factory,
    const std::string_view locale,
    CategoryGroupArray<std::optional<std::vector<BlockingCategoryDetails>>>
        blocking_categories_details,
    LoadedRuleSources loaded_rule_sources,
    CategoryGroupArray<SelectedCategory> global_blocking_categories,
    CategoryGroupArray<BlockingCategoriesOverrides>
        blocking_categories_overrides,
    BlockingCategories document_blocking_categories,
    OverridesSet document_blocking_overrides,
    BlockingCategories first_party_blocking_categories,
    OverridesSet first_party_blocking_overrides,
    std::optional<int> storage_version,
    base::RepeatingClosure schedule_save,
    RuleSourceImpl::RulesCompiler rules_compiler)
    : global_blocking_categories_(std::move(global_blocking_categories)),
      blocking_categories_overrides_(std::move(blocking_categories_overrides)),
      document_blocking_categories_(document_blocking_categories),
      document_blocking_overrides_(std::move(document_blocking_overrides)),
      first_party_blocking_categories_(first_party_blocking_categories),
      first_party_blocking_overrides_(
          std::move(first_party_blocking_overrides)),
      schedule_save_(schedule_save),
      profile_path_(profile_path),
      locale_(locale),
      url_loader_factory_(std::move(url_loader_factory)),
      rules_compiler_(std::move(rules_compiler)),
      file_task_runner_(std::move(file_task_runner)) {
#if BUILDFLAG(IS_APPLE)
  // Exclude the adblocker rules from backups.
  file_task_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](base::FilePath exclusion_path) {
            if (base::CreateDirectoryAndGetError(exclusion_path, nullptr)) {
              base::apple::SetBackupExclusion(exclusion_path);
            }
          },
          profile_path.Append(GetAdBlockerFolderName())));
#endif
  CategoryGroupArray<BlockingCategories> used_categories;
  for (const auto [category, name_and_description] :
       kDefaultBlockingCategoriesNamesAndDescriptions) {
    if (!name_and_description) {
      continue;
    }
    for (CategoryGroup group : CategoryGroups::All()) {
      if (kCategoryGroups[group].Has(category)) {
        used_categories[group].Put(category);
        blocking_categories_details_[group].push_back(
            {.blocking_category = category,
             .name = name_and_description->name == 0
                         ? std::string()
                         : l10n_util::GetStringUTF8(name_and_description->name),
             .description = name_and_description->description == 0
                                ? std::string()
                                : l10n_util::GetStringUTF8(
                                      name_and_description->description),
             .is_default = true});
      }
    }
  }
  for (CategoryGroup group : CategoryGroups::All()) {
    if (!blocking_categories_details[group]) {
      continue;
    }
    for (BlockingCategoryDetails& blocking_category_details :
         *blocking_categories_details[group]) {
      if (used_categories[group].Has(
              blocking_category_details.blocking_category)) {
        // There can't be more than one name per category
        continue;
      }

      used_categories[group].Put(blocking_category_details.blocking_category);
      blocking_categories_details_[group].push_back(
          std::move(blocking_category_details));
    }
  }

  absl::flat_hash_set<base::Uuid, base::UuidHash> seen_presets;

  for (auto& [id, loaded_rule_source] : loaded_rule_sources) {
    std::optional<std::pair<std::string_view, const PresetInfo*>> found_preset;
    CHECK(loaded_rule_source.params.location.id() == id);
    if (loaded_rule_source.preset_id) {
      const auto preset = kPresetSources.find(
          loaded_rule_source.preset_id->AsLowercaseString());
      if (preset == kPresetSources.end()) {
        // No longer supported preset. Discard it.
        continue;
      }
      found_preset = {preset->first, &preset->second};
    } else if (std::visit(absl::Overload{[&](GURL url) {
                                           return url.DomainIs(
                                               kVivaldiPresetUrlHost);
                                         },
                                         [&](base::FilePath) { return false; }},
                          loaded_rule_source.params.location.location())) {
      // Only presets should have a URL pointing to our domain. Check if this is
      // a preset which lost its id (Will happen in migration from v13 to v14)
      for (const auto& [preset_id, preset] : kPresetSources) {
        if (preset.url ==
            std::get<GURL>(loaded_rule_source.params.location.location())
                .spec()) {
          found_preset = {preset_id, &preset};
          break;
        }
      }

      if (!found_preset) {
        // Specific test for migrating the old DDG list since its URL has
        // changed and its UUID used to not be stored.
        if (std::get<GURL>(loaded_rule_source.params.location.location())
                .spec() == kDDGOldURL) {
          found_preset = {kDDGTrackerRadarUUID,
                          &kPresetSources.at(kDDGTrackerRadarUUID)};
          // The default storage migration steps potentially add these
          // categories, but we now use the EasyList at those levels.
          loaded_rule_source.params.enabled_for_categories.Remove(
              BlockingCategory::kAdBlocking2);
          loaded_rule_source.params.enabled_for_categories.Remove(
              BlockingCategory::kAdBlocking3);
        } else {
          // Not actually a preset. This is not allowed, so we discard it.
          continue;
        }
      }
    }

    std::optional<RuleSourceImpl::PresetDetailsParams> preset_details_params;
    if (found_preset) {
      auto [preset_id, preset] = *found_preset;

      if (preset->source_details.category_group == CategoryGroup::kInternal) {
        // Internal lists
        loaded_rule_source.params.enabled_for_categories =
            preset->initial_enabled_categories;
      }

      preset_details_params.emplace(
          base::Uuid::ParseLowercase(preset_id), preset->source_details,
          PresetMatchesCurrentLocale(preset->source_details, locale_));
      GURL preset_url(preset->url);
      CHECK(preset_url.DomainIs(kVivaldiPresetUrlHost));
      auto validated_location =
          RuleSourceImpl::ValidatedLocation::Create(GURL(preset_url));
      CHECK(validated_location);
      loaded_rule_source.params.location = std::move(*validated_location);

      if (storage_version && storage_version < 14) {
        if (!preset->source_details.is_toggle_group &&
            preset->initial_enabled_categories.Has(
                BlockingCategory::kAdBlocking3) &&
            preset_details_params->matches_current_locale.value_or(true)) {
          loaded_rule_source.params.enabled_for_categories.Put(
              BlockingCategory::kAdBlocking3);
        }
      }

      seen_presets.insert(preset_details_params->id);
    }

    // Unretained is safe, since we own the rule source.
    rule_sources_.try_emplace(
        loaded_rule_source.params.location.id(), profile_path_,
        url_loader_factory_, file_task_runner_, rules_compiler_,
        base::BindRepeating(&RuleManagerImpl::OnRuleSourceUpdated,
                            base::Unretained(this)),
        loaded_rule_source.params, std::move(preset_details_params));
  }

  for (const auto& [id, preset] : kPresetSources) {
    auto uuid = base::Uuid::ParseLowercase(id);
    if (seen_presets.contains(uuid)) {
      continue;
    }

    GURL preset_url(preset.url);
    CHECK(preset_url.DomainIs(kVivaldiPresetUrlHost));

    auto validated_location =
        RuleSourceImpl::ValidatedLocation::Create(preset_url);
    CHECK(validated_location);

    // We can't conflict with a user-provided list, since they can't be from
    // a url with the same hostname, so hitting this would imply we added
    // two presets with the same URL
    CHECK(!rule_sources_.contains(validated_location->id()));

    RuleSourceImpl::Params params{.location = std::move(*validated_location),
                                  .settings = preset.initial_settings};

    RuleSourceImpl::PresetDetailsParams preset_details_params{
        .id = base::Uuid::ParseLowercase(id),
        .data = preset.source_details,
        .matches_current_locale =
            PresetMatchesCurrentLocale(preset.source_details, locale_)};

    bool skip_enabling_preset_in_light_and_normal = false;
    if (storage_version && storage_version < 14 &&
        !preset_details_params.matches_current_locale) {
      // These lists were considered always present in the past. If they were
      // not found above, that means they had been explicitly disabled.
      skip_enabling_preset_in_light_and_normal =
          id == kDDGTrackerRadarUUID || id == kPartnerListUUID ||
          id == kEasyListUUID || id == kABPAntiCVUUID || id == kAntiAdblockUUID;
    }

    if (preset_details_params.matches_current_locale.value_or(true)) {
      if (preset.source_details.is_toggle_group) {
        if (!skip_enabling_preset_in_light_and_normal) {
          params.enabled_for_categories =
              preset.initial_enabled_toggle_group
                  ? kCategoryGroups.at(preset.source_details.category_group)
                  : BlockingCategories();
        }
      } else {
        params.enabled_for_categories = preset.initial_enabled_categories;
        if (skip_enabling_preset_in_light_and_normal) {
          params.enabled_for_categories.Remove(BlockingCategory::kAdBlocking1);
          params.enabled_for_categories.Remove(BlockingCategory::kAdBlocking2);
        }
      }
    }

    // Unretained is safe, since we own the rule source.
    rule_sources_.try_emplace(
        params.location.id(), profile_path_, url_loader_factory_,
        file_task_runner_, rules_compiler_,
        base::BindRepeating(&RuleManagerImpl::OnRuleSourceUpdated,
                            base::Unretained(this)),
        params, std::move(preset_details_params));
  }

  // Ensure consistency
  for (CategoryGroup group : CategoryGroups::All()) {
    for (BlockingCategory category :
         base::Difference(kCategoryGroups[group], used_categories[group])) {
      ClearBlockingCategory(category);
    }
  }
}  // namespace adblock_filter

RuleManagerImpl::~RuleManagerImpl() = default;

void RuleManagerImpl::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void RuleManagerImpl::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

base::expected<uint32_t, std::string> RuleManagerImpl::AddRulesSource(
    RuleSource::Location location,
    RuleSourceSettings settings,
    RuleSource::Purpose purpose,
    std::optional<BlockingCategory> enable_for_category) {
  auto validated_location = RuleSourceImpl::ValidatedLocation::Create(location);
  // If a source with the same id exists, that means the corresponding known
  // source was already added
  if (!validated_location) {
    return base::unexpected(l10n_util::GetStringUTF8(
        IDS_VIVALDI_ADBLOCKER_ADD_SOURCE_INVALID_LOCATION));
  }

  // Don't allow adding rule sources that might conflict with our own preset
  // urls.
  std::optional<std::string> error = std::visit(
      absl::Overload{
          [&](GURL url) -> std::optional<std::string> {
            if (url.DomainIs(kVivaldiPresetUrlHost)) {
              return l10n_util::GetStringUTF8(
                  IDS_VIVALDI_ADBLOCKER_ADD_SOURCE_PRESET_HOST_ERROR);
            }

            // We don't bother speeding this up by caching the mirrored_from
            // urls since this isn't expected to run very often and there
            // should typically be at most 150 items in this list.
            for (const auto& [_, rule_source] : this->rule_sources()) {
              if (rule_source.preset_details_impl() &&
                  rule_source.GetParsedMetadata() &&
                  url == rule_source.GetParsedMetadata()->mirrored_from) {
                return l10n_util::GetStringFUTF8(
                    IDS_VIVALDI_ADBLOCKER_ADD_SOURCE_MATCHES_PRESET_ERROR,
                    base::UTF8ToUTF16(rule_source.GetTitle()));
              }
            }
            return std::nullopt;
          },
          [&](base::FilePath) -> std::optional<std::string> {
            return std::nullopt;
          }},
      validated_location->location());

  if (error) {
    return base::unexpected(*error);
  }

  auto existing = rule_sources_.find(validated_location->id());
  if (existing != rule_sources_.end()) {
    return base::unexpected(l10n_util::GetStringFUTF8(
        IDS_VIVALDI_ADBLOCKER_ADD_SOURCE_EXISTS_ERROR,
        base::UTF8ToUTF16(existing->second.GetTitle())));
  }

  RuleSourceImpl::Params params{.location = std::move(*validated_location),
                                .settings = {.public_settings = settings},
                                .purpose = purpose};

  if (enable_for_category && kCategoryGroups.at(CategoryGroup::kAdBlocking)
                                 .Has(*enable_for_category)) {
    params.enabled_for_categories = {*enable_for_category};
  }

  auto added_source = rule_sources_.try_emplace(
      params.location.id(), profile_path_, url_loader_factory_,
      file_task_runner_, rules_compiler_,
      base::BindRepeating(&RuleManagerImpl::OnRuleSourceUpdated,
                          base::Unretained(this)),
      params, std::nullopt);

  CHECK(added_source.second);

  // No need to send a notification or save here. The new rule source will
  // immediately trigger one.

  return added_source.first->first;
}

bool RuleManagerImpl::DeleteRuleSource(uint32_t source_id) {
  auto rule_source = rule_sources_.find(source_id);
  if (rule_source == rule_sources_.end())
    return true;

  if (rule_source->second.GetPresetDetails()) {
    return false;
  }

  rule_source->second.Cleanup();

  // Remmove the node from the map, but do not delete it yet  to let observers
  // access the rule source if they have a pointer to it.
  auto removed = rule_sources_.extract(rule_source);
  observers_.Notify(&Observer::OnRuleSourceRemoved, source_id);

  schedule_save_.Run();

  return true;
}

std::map<uint32_t, const RuleSource&> RuleManagerImpl::GetRuleSources() const {
  std::map<uint32_t, const RuleSource&> result;
  for (const auto& [id, source] : rule_sources_) {
    result.emplace(id, source);
  }
  return result;
}

#if BUILDFLAG(IS_ANDROID)
std::map<int64_t, const RuleSource&> RuleManagerImpl::GetRuleSourcesInt64t()
    const {
  std::map<int64_t, const RuleSource&> result;
  for (const auto& [id, source] : rule_sources_) {
    result.emplace(id, source);
  }
  return result;
}
#endif  // BUILDFLAG(IS_ANDROID)

RuleSource* RuleManagerImpl::GetRuleSource(uint32_t source_id) {
  auto rule_source = rule_sources_.find(source_id);
  if (rule_source == rule_sources_.end())
    return nullptr;
  return &rule_source->second;
}

bool RuleManagerImpl::HasPartnerListEnabled() const {
  return !enabled_partner_source_ids_.empty();
}

void RuleManagerImpl::SetGlobalBlockingCategory(
    CategoryGroup group,
    SelectedCategory selected_category) {
  CHECK(!selected_category.blocking_category ||
        kCategoryGroups[group].Has(*selected_category.blocking_category));
  CHECK(
      !selected_category.blocking_category ||
      !GetInactiveCategories(group).Has(*selected_category.blocking_category));
  global_blocking_categories_[group] = selected_category;
  schedule_save_.Run();
  observers_.Notify(&Observer::OnGlobalBlockingCategoryChanged, group,
                    selected_category);
}

const SelectedCategories& RuleManagerImpl::GetGlobalBlockingCategories() const {
  return global_blocking_categories_;
}

bool RuleManagerImpl::SetBlockingCategoryOverride(
    std::string_view domain,
    CategoryGroup group,
    std::optional<SelectedCategory> selected_category) {
  return ProcessDomainForOverride(
      domain, !selected_category,
      [this, group, selected_category](std::string canonicalized_domain) {
        if (!selected_category) {
          blocking_categories_overrides_[group].erase(canonicalized_domain);
        } else {
          CHECK(!selected_category->blocking_category ||
                kCategoryGroups[group].Has(
                    *selected_category->blocking_category));
          CHECK(!selected_category->blocking_category ||
                !GetInactiveCategories(group).Has(
                    *selected_category->blocking_category));
          blocking_categories_overrides_[group][canonicalized_domain] =
              *selected_category;
        }

        schedule_save_.Run();
        observers_.Notify(&Observer::OnBlockingCategoryOverrideChanged, group,
                          canonicalized_domain, selected_category);
      });
}

const RuleManager::BlockingCategoriesOverrides&
RuleManagerImpl::GetAllBlockingCategoryOverrides(CategoryGroup group) const {
  return blocking_categories_overrides_[group];
}

void RuleManagerImpl::RemoveAllBlockingCategoryOverrides(CategoryGroup group) {
  blocking_categories_overrides_[group].clear();
  schedule_save_.Run();
  observers_.Notify(&Observer::OnBlockingCategoryOverrideChanged, group,
                    std::nullopt, std::nullopt);
}

CategoryGroupArray<SelectedCategory>
RuleManagerImpl::GetBlockingCategoriesForOrigin(const url::Origin& origin) {
  CategoryGroupArray<SelectedCategory> result;
  // Allow all requests made by extensions.
  if (origin.scheme() == "chrome-extension")
    return result;

  if (origin.opaque()) {
    return global_blocking_categories_;
  }

  std::string_view canonicalized_host(origin.host());
  if (canonicalized_host.empty()) {
    return global_blocking_categories_;
  }

  CategoryGroups missing_groups = CategoryGroups::All();

  // If the host name ends with a dot, then ignore it.
  if (canonicalized_host.back() == '.')
    canonicalized_host.remove_suffix(1);

  for (size_t position = 0;; ++position) {
    const std::string_view subdomain = canonicalized_host.substr(position);

    CategoryGroups found_groups;
    for (CategoryGroup group : missing_groups) {
      auto blocking_categories_override =
          blocking_categories_overrides_[group].find(std::string(subdomain));
      if (blocking_categories_override !=
          blocking_categories_overrides_[group].end()) {
        result[group] = blocking_categories_override->second;
        found_groups.Put(group);
      }
    }

    missing_groups.RemoveAll(found_groups);
    if (missing_groups.empty()) {
      break;
    }

    position = canonicalized_host.find('.', position);
    if (position == std::string_view::npos)
      break;
  }

  for (CategoryGroup group : missing_groups) {
    result[group] = global_blocking_categories_[group];
  }

  return result;
}

void RuleManagerImpl::OnRuleSourceUpdated(const RuleSource& rule_source) {
  if (rule_source.GetPurpose() == RuleSource::Purpose::kPartners) {
    if (rule_source.GetEnabledForCategories().empty()) {
      enabled_partner_source_ids_.erase(rule_source.GetId());
    } else {
      enabled_partner_source_ids_.insert(rule_source.GetId());
    }
  }
  schedule_save_.Run();
  observers_.Notify(&Observer::OnRuleSourceUpdated, rule_source);
}

void RuleManagerImpl::OnCompiledRulesReadFailed(uint32_t source_id) {
  rule_sources_.at(source_id).Recompile();
}

bool RuleManagerImpl::SetAdBlockingCategoryName(
    std::optional<BlockingCategory> category,
    std::optional<std::string> name) {
  if (name &&
      base::CountUnicodeCharacters(*name) > kMaxBlockingLevelNameCharacters) {
    return false;
  }

  CHECK(!category || kAdBlockingCategories.Has(*category));
  if (!name && !category) {
    // Nothing to do
    return true;
  }

  BlockingCategories unused_categories = kAdBlockingCategories;
  for (auto details =
           blocking_categories_details_[CategoryGroup::kAdBlocking].begin();
       details !=
       blocking_categories_details_[CategoryGroup::kAdBlocking].end();
       details++) {
    if (category == details->blocking_category) {
      if (details->is_default) {
        // Cannot rename a default category.
        return false;
      }

      if (name) {
        if (details->name == *name) {
          // Nothing to do
          return true;
        }
        details->name = *name;
      } else {
        if (GetGlobalBlockingCategories()[CategoryGroup::kAdBlocking]
                .blocking_category == details->blocking_category) {
          // Cannot remove a category currently selected at the global level.
          return false;
        }
        ClearBlockingCategory(details->blocking_category);

        // This invalidates the iterator, but we bail out shortly after.
        blocking_categories_details_[CategoryGroup::kAdBlocking].erase(details);
      }
      observers_.Notify(&Observer::OnBlockingCategoryNameChanged, *category,
                        false, name);
      schedule_save_.Run();
      return true;
    }
    unused_categories.Remove(details->blocking_category);
  }

  // Implied by the code above
  CHECK(name);

  if (!category) {
    if (unused_categories.empty()) {
      return false;
    }
    category = *unused_categories.begin();
  }
  // This category is being re-enabled. Make sure the source selection is
  // brand-new;
  ResetBlockingCategoryPresets(*category, true);
  blocking_categories_details_[CategoryGroup::kAdBlocking].push_back(
      {.blocking_category = *category, .name = *name});

  observers_.Notify(&Observer::OnBlockingCategoryNameChanged, *category, true,
                    name);
  schedule_save_.Run();

  return true;
}

bool RuleManagerImpl::SetAdBlockingCategoryDescription(
    BlockingCategory category,
    std::string description) {
  for (BlockingCategoryDetails& details :
       blocking_categories_details_[CategoryGroup::kAdBlocking]) {
    if (category != details.blocking_category) {
      continue;
    }
    if (details.is_default) {
      // Cannot change the description a default category.
      return false;
    }

    details.description = std::move(description);

    observers_.Notify(&Observer::OnBlockingCategoryDescriptionChanged, category,
                      details.description);
    schedule_save_.Run();
    return true;
  }

  // No matching custom category
  return false;
}

const std::vector<RuleManager::BlockingCategoryDetails>&
RuleManagerImpl::GetBlockingCategoriesDetails(CategoryGroup group) const {
  return blocking_categories_details_[group];
}

void RuleManagerImpl::ClearBlockingCategory(BlockingCategory category) {
  for (CategoryGroup group : CategoryGroups::All()) {
    if (kCategoryGroups[group].Has(category)) {
      CHECK(global_blocking_categories_[group].blocking_category != category);

      std::set<std::string> domains_to_notify;

      std::erase_if(
          blocking_categories_overrides_[group],
          [category, &domains_to_notify](const auto& category_override) {
            bool erase = category_override.second.blocking_category == category;

            if (erase) {
              domains_to_notify.insert(category_override.first);
            }

            return erase;
          });

      for (std::string domain_to_notify : domains_to_notify) {
        observers_.Notify(&Observer::OnBlockingCategoryOverrideChanged, group,
                          domain_to_notify, std::nullopt);
      }
    }
  }
}

BlockingCategories RuleManagerImpl::GetInactiveCategories(
    CategoryGroup group) const {
  BlockingCategories inactive_categories = kCategoryGroups[group];
  for (const BlockingCategoryDetails& blocking_category_details :
       blocking_categories_details_[group]) {
    // There can't be more than one name per category
    inactive_categories.Remove(blocking_category_details.blocking_category);
  }

  return inactive_categories;
}

bool RuleManagerImpl::ResetBlockingCategoryPresets(
    BlockingCategory category,
    bool disable_custom_sources) {
  for (auto& [_, source] : rule_sources_) {
    bool enable = false;
    if (source.preset_details_impl()) {
      const PresetInfo& preset_info = kPresetSources.at(
          source.preset_details_impl()->id().AsLowercaseString());
      if (preset_info.source_details.is_toggle_group) {
        continue;
      }

      std::optional<bool> preset_matches_current_locale =
          PresetMatchesCurrentLocale(preset_info.source_details, locale_);

      enable = (preset_matches_current_locale.value_or(true) &&
                preset_info.initial_enabled_categories.Has(category));
    } else if (!disable_custom_sources) {
      continue;
    }

    RuleSource::CategoryWiseToggler* toggler =
        std::get<RuleSource::CategoryWiseToggler*>(source.GetTogglerTrait());
    if (enable) {
      toggler->EnableForCategory(category);
    } else {
      toggler->DisableForCategory(category);
    }
  }

  if (kDefaultDocumentBlockingCategories.Has(category)) {
    EnableDocumentBlockingForCategory(category);
  } else {
    DisableDocumentBlockingForCategory(category);
  }

  if (kDefaultFirstPartyBlockingCategories.Has(category)) {
    EnableFirstPartyBlockingForCategory(category);
  } else {
    DisableFirstPartyBlockingForCategory(category);
  }

  schedule_save_.Run();

  return true;
}

void RuleManagerImpl::EnableDocumentBlockingForCategory(
    BlockingCategory category) {
  if (document_blocking_categories_.Has(category)) {
    return;
  }

  document_blocking_categories_.Put(category);
  schedule_save_.Run();

  observers_.Notify(&Observer::OnDocumentBlockingCategoriesChanged,
                    document_blocking_categories_);
}

void RuleManagerImpl::DisableDocumentBlockingForCategory(
    BlockingCategory category) {
  if (!document_blocking_categories_.Has(category)) {
    return;
  }

  document_blocking_categories_.Remove(category);
  schedule_save_.Run();

  observers_.Notify(&Observer::OnDocumentBlockingCategoriesChanged,
                    document_blocking_categories_);
}

BlockingCategories RuleManagerImpl::GetDocumentBlockingCategories() const {
  return document_blocking_categories_;
}

bool RuleManagerImpl::SetDocumentBlockingOverride(
    std::string_view domain,
    std::optional<DocumentBlockingOverrideType> do_override) {
  return ProcessDomainForOverride(
      domain, !do_override,
      [this, do_override](std::string canonicalized_domain) {
        if (!do_override) {
          document_blocking_overrides_.erase(canonicalized_domain);
        } else {
          switch (*do_override) {
            case DocumentBlockingOverrideType::kPermanent:
              document_blocking_overrides_.insert(canonicalized_domain);
              break;
            case DocumentBlockingOverrideType::kTemporary:
              temporary_document_blocking_overrides_
                  .try_emplace(canonicalized_domain)
                  .first->second.Start(
                      FROM_HERE, kTemporaryOverrideDelay,
                      base::BindOnce(&RuleManagerImpl::
                                         ClearTemporaryDocumentBlockingOverride,
                                     base::Unretained(this),
                                     canonicalized_domain));
              break;
          }
        }

        if (do_override != DocumentBlockingOverrideType::kTemporary) {
          schedule_save_.Run();
        }

        NotifyDocumentBLockingOverrideChanged(canonicalized_domain);
      });
}

void RuleManagerImpl::ClearTemporaryDocumentBlockingOverride(
    std::string domain) {
  temporary_document_blocking_overrides_.erase(domain);
  NotifyDocumentBLockingOverrideChanged(domain);
}

void RuleManagerImpl::NotifyDocumentBLockingOverrideChanged(
    std::string_view domain) {
  std::optional<DocumentBlockingOverrideType> override_type;
  if (document_blocking_overrides_.contains(domain)) {
    override_type = DocumentBlockingOverrideType::kPermanent;
  } else if (temporary_document_blocking_overrides_.contains(
                 std::string(domain))) {
    override_type = DocumentBlockingOverrideType::kTemporary;
  }

  observers_.Notify(&Observer::OnDocumentBlockingOverrideChanged, domain,
                    override_type);
}

const RuleManager::OverridesSet&
RuleManagerImpl::GetAllDocumentBlockingOverrides() const {
  return document_blocking_overrides_;
}

void RuleManagerImpl::RemoveAllDocumentBlockingOverrides() {
  document_blocking_overrides_.clear();
  schedule_save_.Run();

  observers_.Notify(&Observer::OnDocumentBlockingOverrideChanged, std::nullopt,
                    std::nullopt);
}

std::optional<RuleManager::DocumentBlockingOverrideType>
RuleManagerImpl::GetDocumentBlockingOverrideForOrigin(
    const url::Origin& origin) const {
  if (origin.opaque()) {
    return std::nullopt;
  }

  std::string_view canonicalized_host(origin.host());
  if (canonicalized_host.empty()) {
    return std::nullopt;
  }

  // If the host name ends with a dot, then ignore it.
  if (canonicalized_host.back() == '.')
    canonicalized_host.remove_suffix(1);

  std::optional<DocumentBlockingOverrideType> result;
  for (size_t position = 0;; ++position) {
    const std::string_view subdomain = canonicalized_host.substr(position);

    if (document_blocking_overrides_.contains(std::string(subdomain))) {
      // Permanent overrides take precedence
      return DocumentBlockingOverrideType::kPermanent;
    }

    if (temporary_document_blocking_overrides_.contains(
            std::string(subdomain))) {
      result = DocumentBlockingOverrideType::kTemporary;
    }

    position = canonicalized_host.find('.', position);
    if (position == std::string_view::npos)
      break;
  }

  return result;
}

void RuleManagerImpl::EnableFirstPartyBlockingForCategory(
    BlockingCategory category) {
  if (first_party_blocking_categories_.Has(category)) {
    return;
  }

  first_party_blocking_categories_.Put(category);
  schedule_save_.Run();

  observers_.Notify(&Observer::OnFirstPartyBlockingCategoriesChanged,
                    first_party_blocking_categories_);
}

void RuleManagerImpl::DisableFirstPartyBlockingForCategory(
    BlockingCategory category) {
  if (!first_party_blocking_categories_.Has(category)) {
    return;
  }

  first_party_blocking_categories_.Remove(category);
  schedule_save_.Run();

  observers_.Notify(&Observer::OnFirstPartyBlockingCategoriesChanged,
                    first_party_blocking_categories_);
}

BlockingCategories RuleManagerImpl::GetFirstPartyBlockingCategories() const {
  return first_party_blocking_categories_;
}

bool RuleManagerImpl::SetFirstPartyBlockingOverride(std::string_view domain,
                                                    bool do_override) {
  return ProcessDomainForOverride(
      domain, !do_override,
      [this, do_override](std::string canonicalized_domain) {
        if (do_override) {
          first_party_blocking_overrides_.insert(canonicalized_domain);
        } else {
          first_party_blocking_overrides_.erase(canonicalized_domain);
        }

        schedule_save_.Run();
        observers_.Notify(&Observer::OnFirstPartyBlockingOverrideChanged,
                          canonicalized_domain, do_override);
      });
}

const RuleManager::OverridesSet&
RuleManagerImpl::GetAllFirstPartyBlockingOverrides() const {
  return first_party_blocking_overrides_;
}

void RuleManagerImpl::RemoveAllFirstPartyBlockingOverrides() {
  first_party_blocking_overrides_.clear();
  schedule_save_.Run();

  observers_.Notify(&Observer::OnFirstPartyBlockingOverrideChanged,
                    std::nullopt, false);
}

bool RuleManagerImpl::GetFirstPartyBlockingOverrideForOrigin(
    const url::Origin& origin) const {
  if (origin.opaque()) {
    return false;
  }

  std::string_view canonicalized_host(origin.host());
  if (canonicalized_host.empty()) {
    return false;
  }

  // If the host name ends with a dot, then ignore it.
  if (canonicalized_host.back() == '.')
    canonicalized_host.remove_suffix(1);

  for (size_t position = 0;; ++position) {
    const std::string_view subdomain = canonicalized_host.substr(position);

    if (first_party_blocking_overrides_.contains(std::string(subdomain))) {
      return true;
    }

    position = canonicalized_host.find('.', position);
    if (position == std::string_view::npos)
      break;
  }

  return false;
}

}  // namespace adblock_filter
