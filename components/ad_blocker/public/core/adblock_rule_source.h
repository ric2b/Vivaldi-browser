// Copyright (c) 2026 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_RULE_SOURCE_H_
#define COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_RULE_SOURCE_H_

#include <string>
#include <variant>

#include "base/containers/enum_array.h"
#include "base/containers/fixed_flat_map.h"
#include "base/files/file_path.h"
#include "components/ad_blocker/public/core/adblock_types.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace adblock_filter {
class RuleSource {
 public:
  // Describes the kind of items a block list is designed to block. Mostly used
  // as a mean of organizing rule sources and stats.
  // The value of this enum are
  // stored at a couple of places, so they must remain stable.
  // GENERATED_JAVA_ENUM_PACKAGE: org.vivaldi.browser.adblock
  enum class Purpose {
    kFirst = 0,
    kPrivacy = 0,
    kAds = 1,
    kPartners = 2,
    kSecurity = 3,
    kAnnoyances = 4,
    kCookies = 5,
    kMobile = 6,
    kSocialWidgets = 7,
    kOther = 8,
    kLast = 8,
  };

  using Purposes = base::EnumSet<Purpose, Purpose::kFirst, Purpose::kLast>;

  template <typename T>
  using PurposeArray =
      base::EnumArray<T, Purpose, Purpose::kFirst, Purpose::kLast>;

  // Used by presets sources to signify which country websites they apply to.
  // GENERATED_JAVA_ENUM_PACKAGE: org.vivaldi.browser.adblock
  enum class Country {
    kFirst = 0,
    kAlgeria = kFirst,
    kArgentina,
    kAustria,
    kBelgium,
    kBulgaria,
    kBrazil,
    kCanada,
    kChina,
    kColombia,
    kCroatia,
    kCyprus,
    kCzechia,
    kDenmark,
    kEgypt,
    kEstonia,
    kFinland,
    kFrance,
    kGermany,
    kGreece,
    kHungary,
    kIceland,
    kIndia,
    kIndonesia,
    kIsrael,
    kItaly,
    kKazakhstan,
    kKorea,
    kLatvia,
    kLithuania,
    kMoldova,
    kMorocco,
    kNepal,
    kNetherlands,
    kNorthMacedonia,
    kNorway,
    kPoland,
    kPortugal,
    kRomania,
    kRussianFederation,
    kSaudiArabia,
    kSerbia,
    kSlovakia,
    kSlovenia,
    kSpain,
    kSriLanka,
    kSwitzerland,
    kTaiwan,
    kThailand,
    kTürkiye,
    kUkraine,
    kUzbekistan,
    kVietNam,
    kLast = kVietNam
  };

  using Countries = base::EnumSet<Country, Country::kFirst, Country::kLast>;

  static constexpr auto kCountryToCountryCode =
      base::MakeFixedFlatMap<Country, std::string_view>(
          {{Country::kAlgeria, "DZ"},
           {Country::kArgentina, "AR"},
           {Country::kAustria, "AT"},
           {Country::kBelgium, "BE"},
           {Country::kBrazil, "BR"},
           {Country::kBulgaria, "BG"},
           {Country::kCanada, "CA"},
           {Country::kColombia, "CO"},
           {Country::kCroatia, "HR"},
           {Country::kCyprus, "CY"},
           {Country::kChina, "CN"},
           {Country::kCzechia, "CZ"},
           {Country::kDenmark, "DK"},
           {Country::kEgypt, "EG"},
           {Country::kEstonia, "EE"},
           {Country::kFinland, "FI"},
           {Country::kGermany, "DE"},
           {Country::kFrance, "FR"},
           {Country::kGreece, "GR"},
           {Country::kHungary, "HU"},
           {Country::kIceland, "IS"},
           {Country::kIndia, "IN"},
           {Country::kIndonesia, "ID"},
           {Country::kIsrael, "IL"},
           {Country::kItaly, "IT"},
           {Country::kKazakhstan, "KZ"},
           {Country::kKorea, "KR"},
           {Country::kLatvia, "LV"},
           {Country::kLithuania, "LT"},
           {Country::kMoldova, "MD"},
           {Country::kMorocco, "MA"},
           {Country::kNepal, "NP"},
           {Country::kNetherlands, "NL"},
           {Country::kNorthMacedonia, "MK"},
           {Country::kNorway, "NO"},
           {Country::kPoland, "PL"},
           {Country::kPortugal, "PT"},
           {Country::kRomania, "RO"},
           {Country::kRussianFederation, "RU"},
           {Country::kSaudiArabia, "SA"},
           {Country::kSerbia, "RS"},
           {Country::kSlovakia, "SK"},
           {Country::kSlovenia, "SI"},
           {Country::kSpain, "ES"},
           {Country::kSriLanka, "LK"},
           {Country::kSwitzerland, "CH"},
           {Country::kTaiwan, "TW"},
           {Country::kThailand, "TH"},
           {Country::kTürkiye, "TR"},
           {Country::kUkraine, "UA"},
           {Country::kUzbekistan, "UZ"},
           {Country::kVietNam, "VN"}});

  // Used by presets sources to signify which language websites they apply to.
  // It might be tempting to use two-letter language codes here (kNo, etc...),
  // but it is fraught, since the Kazak language code is kk, which results in an
  // unacceptable constant name.
  // GENERATED_JAVA_ENUM_PACKAGE: org.vivaldi.browser.adblock
  enum class Language {
    kFirst = 0,
    kAfrikaans = kFirst,
    kArabic,
    kAragonese,
    kAssamese,
    kAsturian,
    kBasque,
    kBelarusian,
    kBengali,
    kBosnian,
    kBreton,
    kBulgarian,
    kCakchiquel,
    kCatalan,
    kChicahuaxtlaTriqui,
    kChinese,
    kCroatian,
    kCuscoQuechua,
    kCzech,
    kDanish,
    kDutch,
    kEstonian,
    kFinnish,
    kFrench,
    kFriulian,
    kFulah,
    kGalician,
    kGerman,
    kGreek,
    kGuarani,
    kGujarati,
    kHebrew,
    kHindi,
    kHungarian,
    kIcelandic,
    kIndonesian,
    kItalian,
    kKabyle,
    kKannada,
    kKazak,
    kKorean,
    kLatvian,
    kLigurian,
    kLithuanian,
    kLowerSorbian,
    kLuxembourgish,
    kMacedonian,
    kMalay,
    kMalayalam,
    kMarathi,
    kNepali,
    kNorwegianBokmål,
    kNorwegianNynorsk,
    kOccitan,
    kPolish,
    kPortuguese,
    kPunjabi,
    kRomanian,
    kRomansh,
    kRussian,
    kSantali,
    kSardinian,
    kSerbian,
    kSilesian,
    kSinhala,
    kSlovak,
    kSlovenian,
    kSonghai,
    kSpanish,
    kTamil,
    kTatar,
    kTelugu,
    kThai,
    kTurkish,
    kUighur,
    kUkrainian,
    kUpperSorbian,
    kUzbek,
    kVietnamese,
    kWesternFrisian,
    kLast = kWesternFrisian
  };

  using Languages = base::EnumSet<Language, Language::kFirst, Language::kLast>;

  static constexpr auto kLanguageToLanguageCode =
      base::MakeFixedFlatMap<Language, std::string_view>({
          {Language::kAfrikaans, "af"},
          {Language::kArabic, "ar"},
          {Language::kAragonese, "an"},
          {Language::kAssamese, "as"},
          {Language::kAsturian, "ast"},
          {Language::kBasque, "eu"},
          {Language::kBelarusian, "be"},
          {Language::kBengali, "bn"},
          {Language::kBosnian, "bs"},
          {Language::kBreton, "br"},
          {Language::kBulgarian, "bg"},
          {Language::kCakchiquel, "cak"},
          {Language::kCatalan, "ca"},
          {Language::kChicahuaxtlaTriqui, "trs"},
          {Language::kChinese, "zh"},
          {Language::kCroatian, "hr"},
          {Language::kCuscoQuechua, "quz"},
          {Language::kCzech, "cs"},
          {Language::kDanish, "da"},
          {Language::kDutch, "nl"},
          {Language::kEstonian, "et"},
          {Language::kFinnish, "fi"},
          {Language::kFrench, "fr"},
          {Language::kFriulian, "fur"},
          {Language::kFulah, "ff"},
          {Language::kGalician, "gl"},
          {Language::kGerman, "de"},
          {Language::kGreek, "el"},
          {Language::kGuarani, "gn"},
          {Language::kGujarati, "gu"},
          {Language::kHebrew, "he"},
          {Language::kHindi, "hi"},
          {Language::kHungarian, "hu"},
          {Language::kIcelandic, "is"},
          {Language::kIndonesian, "id"},
          {Language::kItalian, "it"},
          {Language::kKabyle, "kab"},
          {Language::kKannada, "kn"},
          {Language::kKazak, "kk"},
          {Language::kKorean, "ko"},
          {Language::kLatvian, "lv"},
          {Language::kLigurian, "lij"},
          {Language::kLithuanian, "lt"},
          {Language::kLowerSorbian, "dsb"},
          {Language::kLuxembourgish, "lb"},
          {Language::kMacedonian, "mk"},
          {Language::kMalay, "ms"},
          {Language::kMalayalam, "ml"},
          {Language::kMarathi, "mr"},
          {Language::kNepali, "ne"},
          {Language::kNorwegianBokmål, "nb"},
          {Language::kNorwegianNynorsk, "nn"},
          {Language::kOccitan, "oc"},
          {Language::kPolish, "pl"},
          {Language::kPortuguese, "pt"},
          {Language::kPunjabi, "pa"},
          {Language::kRomanian, "ro"},
          {Language::kRomansh, "rm"},
          {Language::kRussian, "ru"},
          {Language::kSantali, "sat"},
          {Language::kSardinian, "sc"},
          {Language::kSerbian, "sr"},
          {Language::kSilesian, "szl"},
          {Language::kSinhala, "si"},
          {Language::kSlovak, "sk"},
          {Language::kSlovenian, "sl"},
          {Language::kSonghai, "son"},
          {Language::kSpanish, "es"},
          {Language::kTamil, "ta"},
          {Language::kTatar, "tt"},
          {Language::kTelugu, "te"},
          {Language::kThai, "th"},
          {Language::kTurkish, "tr"},
          {Language::kUighur, "ug"},
          {Language::kUkrainian, "uk"},
          {Language::kUpperSorbian, "hsb"},
          {Language::kUzbek, "uz"},
          {Language::kVietnamese, "vi"},
          {Language::kWesternFrisian, "fy"},
      });

  // The result of downloading an online rule source.
  // The value of this enum are used for storage, so they must remain stable.
  // GENERATED_JAVA_ENUM_PACKAGE: org.vivaldi.browser.adblock
  enum class DownloadResult {
    kFirst = 0,
    kSuccess = 0,         // Download completed successfully.
    kDownloadFailed = 1,  // Failed to download using the provided URL.
    kReplaceFailed = 2,   // Failed to move the downloaded file to its final
                          // path, replacing the previous one.
    kLast = 2,
  };

  // The result of reading and parsing a downloaded or local rule source.
  // The value of this enum are used for storage, so they must remain stable.
  // GENERATED_JAVA_ENUM_PACKAGE: org.vivaldi.browser.adblock
  enum class ReadResult {
    kFirst = 0,
    kSuccess = 0,                  // Parsing completed successfully.
    kFileNotFound = 1,             // For a local source, the file provided
                                   // didn't seem to exist.
    kFileReadError = 2,            // For a local source, the file provided
                                   // couldn't be read.
    kFileUnsupported = 3,          // The rules file is of an invalid format or
                                   // doesn't contain any valid rule.
    kFailedSavingParsedRules = 4,  // The rules were fetched and compiled
                                   // properly, but the result couldn't be saved
                                   // to the profile.
    kFileTooBig = 5,               // The local file exceeded the maximum size
                                   // allowed for rule lists (50MB).
    kLast = kFileTooBig
  };

  // Summarizes DownloadResult and ReadResult into a single level of error
  // indication.
  // GENERATED_JAVA_ENUM_PACKAGE: org.vivaldi.browser.adblock
  enum class ErrorLevel {
    kFirst = 0,
    kNoError = kFirst,  // Everything is fine
    kNotice,            // The rule source is not yet fully ready. This should
                        // sort itself out.
    kWarning,           // The rule source is there and in use, but something
                        // isn't fully working.
    kError,             // The rule source is unavailable for one or another
                        // reason.
    kLast = kError
  };

  // Extra details for preset rule sources.
  class PresetDetails {
   public:
    virtual ~PresetDetails();

    // This preset is toggled for its whole category group, which means it can
    // only be enabled or disabled for that whole group at once. See
    // TogglerTrait.
    virtual bool HasToggleGroup() const = 0;

    // An explanation of what the rule source does.
    virtual std::optional<std::string> GetDescription() const = 0;

    // A set of countries that this list is useful for.
    virtual Countries GetCountries() const = 0;

    // A set of languages that this list is useful for.
    virtual Languages GetLanguages() const = 0;

    // A set of purposes that apply to this list aside its main purpose.
    virtual Purposes GetOtherPurposes() const = 0;

    // An index to use for ordering rule sources in the UI. Indices are neither
    // contiguous, nor guaranteed to be stable from one build to the next.
    virtual int GetIndex() const = 0;

    // Returns true if this preset is applicable for the locale/region that the
    // user is currently using. This is not present if the list does not have
    // any country or language associated with it.
    virtual std::optional<bool> GetMatchesCurrentLocale() const = 0;
  };

  // Valid types for a rule source location.
  using Location = std::variant<GURL, base::FilePath>;

  // Trait used to enable/disable rule sources for specific blocking categories
  class CategoryWiseToggler {
   public:
    virtual ~CategoryWiseToggler();
    virtual void EnableForCategory(BlockingCategory category) = 0;
    virtual void DisableForCategory(BlockingCategory category) = 0;
  };

  // Trait used to enable/disable rule sources across their whole category group
  class GroupWiseToggler {
   public:
    virtual ~GroupWiseToggler();
    virtual void Enable() = 0;
    virtual void Disable() = 0;
  };

  // Selects how the rule source may be enabled/disabled. Preset sources for
  // which `HasToggleGroup()` is `true` use the `GroupWiseToggler`
  using TogglerTrait = std::variant<CategoryWiseToggler*, GroupWiseToggler*>;

  virtual ~RuleSource();

  // Trigger an immediate attempt to download an updated version of the list. If
  // a download was already in progress, its result will be used and a new one
  // won't be triggered.
  virtual void Fetch() = 0;

  // Identifier. Used throughout the API to refer through this rule source.
  virtual uint32_t GetId() const = 0;

  // Either the url or the path to the file that was used to create this source.
  virtual const Location& GetLocation() const = 0;

  // A string representation of `GetLocation`, useful for UI purposes
  virtual std::string GetPrintableSourceLocation() const = 0;

  // See `RuleSourceSettings`
  virtual const RuleSourceSettings& GetSettings() const = 0;
  // Changes the settings used when parsing this rule source. This will cause
  // the rule source to be re-parsed and recompiled.
  virtual void UpdateSettings(RuleSourceSettings settings) = 0;

  // Which set of BlockingCategory this source is enabled for.
  virtual BlockingCategories GetEnabledForCategories() const = 0;
  // Obtains the trait used to enable or disable this rule source. See
  // `TogglerTrait`
  virtual TogglerTrait GetTogglerTrait() = 0;

  // Which sort of things does this list block.
  virtual Purpose GetPurpose() const = 0;
  // Indicates the sort of things blocked by this rule source, so that it can be
  // reflected in stats. This won't do anything for preset lists.
  virtual void SetPurpose(Purpose purpose) = 0;

  // Returns the fetched title of the list, possibly with annotations for
  // localized or preset lists. If the title could not be fetched, a fallback is
  // provided for presets. Otherwise, this returns the same thing as
  // `GetPrintableSourceLocation`
  virtual std::string GetTitle() const = 0;

  // See `ParsedMetadata`. Unavailable if this is not a source was never
  // successfully parsed.
  virtual const std::optional<ParsedMetadata>& GetParsedMetadata() const = 0;

  // Which group of blocking categories this rule source should be shown for.
  virtual CategoryGroup GetCategoryGroup() const = 0;

  // See PresetDetails. Unavailable if this is not a preset. (So can be used to
  // test if this is a preset.)
  virtual const PresetDetails* GetPresetDetails() const = 0;

  // The last time the source was successfully fetched and the corresponding
  // rules updated.
  virtual std::optional<base::Time> GetLastUpdateTime() const = 0;

  // The result of the last fetch attempt.
  virtual std::optional<DownloadResult> GetDownloadResult() const = 0;

  // The result of the last parsing attempt, following a successful fetch.
  virtual std::optional<ReadResult> GetReadResult() const = 0;

  // Summarizes last_download_result and last_read_result. This can be used for
  // an easy visual indicator. last_download_result and last_read_result should
  // provide details about the actual issues.
  virtual ErrorLevel GetErrorLevel() const = 0;

  // Whether fetching of the rule source is in progress.
  virtual bool IsFetching() const = 0;

  // Provides the localized name for each purpose.
  static PurposeArray<std::string> GetPurposeName();
};
}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_PUBLIC_CORE_ADBLOCK_RULE_SOURCE_H_
