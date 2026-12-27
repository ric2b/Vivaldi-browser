#include "components/omnibox/browser/autocomplete_controller.h"

#include "components/history_embeddings/core/history_embeddings_features.h"
#include "components/omnibox/browser/autocomplete_provider.h"
#include "components/omnibox/browser/page_classification_functions.h"
#include "components/search_engines/template_url_service.h"
#include "components/search_engines/template_url_starter_pack_data.h"
#include "vivaldi/prefs/vivaldi_gen_prefs.h"

bool AutocompleteController::VivaldiShouldRunProvider(
    const AutocompleteProvider* provider) const {
#if BUILDFLAG(IS_ANDROID) // Vivaldi ref. VAB-10952
  if (input_.IsZeroSuggest() &&
      provider->type() == AutocompleteProvider::Type::kVerbatimMatch)
    return true;
#endif
#if BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_IOS)
  if (provider_client_.get()
          ->GetTemplateURLService()
          ->VivaldiIsDefaultOverridden()) {
    switch (provider->type()) {
      case AutocompleteProvider::Type::kSearch:
        return true;
      default:
        return false;
    }
  }
#else
  if (input_.from_search_field) {
    switch (provider->type()) {
      case AutocompleteProvider::Type::kSearch:
        return true;
      case AutocompleteProvider::Type::kDirectMatch:
        return provider_client_.get()->GetPrefs()->GetBoolean(
            vivaldiprefs::kAddressBarSearchDirectMatchEnabled);
      case AutocompleteProvider::Type::kRecentTypedHistory:
        return provider_client_.get()->GetPrefs()->GetBoolean(
            vivaldiprefs::kAddressBarOmniboxShowTypedHistory);
      default:
        return false;
    }
  }
#endif

  if (input_.in_keyword_mode()) {
    AutocompleteInput keyword_input = input_;
    const TemplateURL* keyword_turl =
        AutocompleteInput::GetSubstitutingTemplateURLForInput(
            template_url_service_, &keyword_input);
    if (!keyword_turl)
      return false;
    switch (provider->type()) {
      case AutocompleteProvider::Type::kSearch:
        return true;
      // @history keyword
      case AutocompleteProvider::Type::kHistoryQuick:
      case AutocompleteProvider::Type::kHistoryUrl:
      case AutocompleteProvider::Type::kHistoryEmbeddings:
        return (keyword_turl->starter_pack_id() ==
                template_url_starter_pack_data::StarterPackId::kHistory);
      // @bookmark keyword
      case AutocompleteProvider::Type::kBookmark:
      case AutocompleteProvider::Type::kBookmarkNickname:
        return (keyword_turl->starter_pack_id() ==
                template_url_starter_pack_data::StarterPackId::kBookmarks);
      // @tabs keyword
      case AutocompleteProvider::Type::kOpenTab:
        return (keyword_turl->starter_pack_id() ==
                template_url_starter_pack_data::StarterPackId::kTabs);
      default:
        return false;
    }
  }

  switch (provider->type()) {
    // Allowed Chrome providers ------------------------------------------------
    case AutocompleteProvider::Type::kSearch:
#if BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_IOS)
      return true;
#else
      return provider_client_.get()->GetPrefs()->GetBoolean(
          vivaldiprefs::kAddressBarInlineSearchEnabled);
#endif
    case AutocompleteProvider::Type::kOpenTab:
#if BUILDFLAG(IS_ANDROID)
      // VAB-11216
      return omnibox::IsAndroidHubOrTabSearch(input_.current_page_classification());
#else
      return config_.unscoped_open_tab_suggestions;
#endif
    case AutocompleteProvider::Type::kHistoryEmbeddings:
#if !BUILDFLAG(IS_IOS)
      return provider_client_.get()->GetPrefs()->GetBoolean(
                 vivaldiprefs::kAddressBarOmniboxShowBrowserHistory) &&
             history_embeddings::GetFeatureParameters().omnibox_unscoped;
#else
      return false;
#endif
    case AutocompleteProvider::Type::kHistoryQuick:
    case AutocompleteProvider::Type::kHistoryFuzzy:
      return provider_client_.get()->GetPrefs()->GetBoolean(
          vivaldiprefs::kAddressBarOmniboxShowBrowserHistory);
    case AutocompleteProvider::Type::kBookmark:
      return provider_client_.get()->GetPrefs()->GetBoolean(
          vivaldiprefs::kAddressBarOmniboxBookmarks);
    // Don't run shortcuts provider when history is disabled.
    case AutocompleteProvider::Type::kShortcuts:
      return provider_client_.get()->GetPrefs()->GetBoolean(
          vivaldiprefs::kAddressBarOmniboxShowBrowserHistory);
    case AutocompleteProvider::Type::kFeaturedSearch:
#if BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_IOS)
      return false;
#else
      return true;
#endif
    // Always keep kHistoryUrl enabled: it is suggesting url-what-you-typed
    // which is mandatory to have. (see VB-114310)
    case AutocompleteProvider::Type::kHistoryUrl:
    case AutocompleteProvider::Type::kBuiltin:
    case AutocompleteProvider::Type::kUnscopedExtension:
    case AutocompleteProvider::Type::kCalculator:
#if BUILDFLAG(IS_ANDROID) || BUILDFLAG(IS_IOS)
    case AutocompleteProvider::Type::kMostVisitedSites:
    case AutocompleteProvider::Type::kRecentlyClosedTabs:
    case AutocompleteProvider::Type::kClipboard:
#endif
      return true;
    // Vivaldi providers -------------------------------------------------------
    case AutocompleteProvider::Type::kBookmarkNickname:
      return provider_client_.get()->GetPrefs()->GetBoolean(
          vivaldiprefs::kAddressBarOmniboxShowNicknames);
    case AutocompleteProvider::Type::kDirectMatch:
      return provider_client_.get()->GetPrefs()->GetBoolean(
          vivaldiprefs::kAddressBarSearchDirectMatchEnabled);
    case AutocompleteProvider::Type::kRecentTypedHistory:
      return provider_client_.get()->GetPrefs()->GetBoolean(
                 vivaldiprefs::kAddressBarOmniboxShowTypedHistory) &&
             input_.IsZeroSuggest();
    case AutocompleteProvider::Type::kVivaldiCalculator:
      return provider_client_.get()->GetPrefs()->GetBoolean(
          vivaldiprefs::kAddressBarOmniboxShowVivaldiCalculator);

    default:
      return false;
  }
}
