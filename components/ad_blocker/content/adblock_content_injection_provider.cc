// Copyright (c) 2021 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/adblock_content_injection_provider.h"

#include "components/ad_blocker/content/adblock_document_state.h"
#include "components/ad_blocker/content/adblock_navigation_tracker_impl.h"
#include "components/ad_blocker/content/adblock_rule_service_impl.h"
#include "components/ad_blocker/content/index/adblock_rules_index.h"
#include "components/ad_blocker/content/simple_index_base_query.h"
#include "components/ad_blocker/content/utils.h"
#include "components/ad_blocker/core/types.h"
#include "components/ad_blocker/public/content/adblock_rule_service.h"
#include "components/ad_blocker/public/core/adblock_request_filter_rule_types.h"
#include "components/content_injection/content_injection_service.h"
#include "components/content_injection/content_injection_service_factory.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/common/isolated_world_ids.h"

namespace adblock_filter {
namespace {
constexpr char kContentInjectionPrefix[] = "vivaldi://adblocker/";
constexpr char kJavascriptWorldStableID[] = "adblocker";
constexpr char kJavascriptWorldName[] = "Vivaldi AdBlocker";
}  // namespace

ContentInjectionProvider::ContentInjectionProvider(
    content::BrowserContext* context,
    RuleServiceImpl* rule_service,
    Resources* resources)
    : context_(context), rule_service_(rule_service), resources_(resources) {
  if (resources_->loaded())
    BuildStaticContent();
  else
    resources->AddObserver(this);
}

ContentInjectionProvider::~ContentInjectionProvider() = default;

content_injection::mojom::InjectionsForFramePtr
ContentInjectionProvider::GetInjectionsForFrame(
    const GURL& url,
    content::RenderFrameHost* frame) {
  CHECK(frame);
  auto result = content_injection::mojom::InjectionsForFrame::New();

  if (!url.SchemeIsHTTPOrHTTPS())
    return result;

  std::string stylesheet;

  const RulesIndex* rule_index = rule_service_->GetRuleIndex();
  if (!rule_index) {
    return result;
  }

  const ActivationStates* activations = nullptr;

  // The url we get here comes from the blink document its ref part may have
  // been removed.
  if (url.GetWithoutRef() == frame->GetLastCommittedURL().GetWithoutRef()) {
    activations = &DocumentState::GetActivations(frame);
  } else {
    for (base::SafeRef<content::NavigationHandle> navigation_handle :
         frame->GetPendingCommitCrossDocumentNavigations()) {
      if (navigation_handle->GetURL().GetWithoutRef() == url.GetWithoutRef()) {
        activations =
            &NavigationTrackerImpl::GetForNavigationHandle(*navigation_handle)
                 ->GetActivations();
      }
    }
  }

  std::optional<ActivationStatesImpl> temp_activations;
  if (!activations) {
    if (!CanFilterUrl(url, false)) {
      activations = &RuleServiceImpl::GetDefaultActivations();
    } else {
      // Somehow, we are getting activations for a document for which the
      // url doesn't match this frame. Unclear how this happens.
      content::RenderFrameHost* parent = frame->GetParent();
      url::Origin origin =
          parent ? parent->GetLastCommittedOrigin() : url::Origin::Create(url);
      BlockingCategories active_categories = ToBlockingCategories(
          rule_service_->GetRuleManager()->GetBlockingCategoriesForOrigin(
              origin));
      temp_activations.emplace(
          active_categories,
          &rule_index->FindActivations(active_categories,
                                       SimpleIndexBaseQuery(url, origin)),
          nullptr);
      activations = &*temp_activations;
    }
  }
  CHECK(activations);

  BlockingCategories active_categories = activations->GetActiveCategories();
  BlockingCategories generic_hide_categories =
      activations->HasActivationDecision(ActivationType::kGenericHide,
                                         RuleDecision::kPass);
  RulesIndex::InjectionData injection_data =
      rule_index->GetInjectionDataForOrigin(
          url::Origin::Create(url), active_categories,
          activations->HasActivationDecision(ActivationType::kSpecificHide,
                                             RuleDecision::kPass),
          generic_hide_categories);

  BlockingCategories default_stylesheet_categories = active_categories;
  default_stylesheet_categories.RemoveAll(generic_hide_categories);
  stylesheet += rule_index->GetDefaultStylesheet(default_stylesheet_categories);
  stylesheet += injection_data.stylesheet;

  for (auto& injection : injection_data.scriptlet_injections) {
    auto enabled_injection =
        content_injection::mojom::EnabledStaticInjection::New();
    enabled_injection->key =
        std::string(kContentInjectionPrefix) + injection.first;
    // uBO uses 1-based placeholders, but the content-injection implementation
    // takes 0-based placeholders for simplicity.
    // Therefore, we insert an empty placeholder so that the remaining
    // placeholders match the 1-based index.
    // abp and adg both use a single placeholder which we chose to number as
    // 1 to match this scheme.
    enabled_injection->placeholder_replacements.push_back(std::string());
    for (auto& placeholder_replacement : injection.second) {
      enabled_injection->placeholder_replacements.push_back(
          std::move(placeholder_replacement));
    }
    result->static_injections.push_back(std::move(enabled_injection));
  }

  if (!stylesheet.empty()) {
    auto dynamic_injection =
        content_injection::mojom::DynamicInjectionItem::New();
    dynamic_injection->content = std::move(stylesheet);
    dynamic_injection->metadata =
        content_injection::mojom::InjectionItemMetadata::New();
    dynamic_injection->metadata->run_time =
        content_injection::mojom::ItemRunTime::kDocumentStart;
    dynamic_injection->metadata->type =
        content_injection::mojom::ItemType::kCSS;
    dynamic_injection->metadata->stylesheet_origin =
        content_injection::mojom::StylesheetOrigin::kUser;

    result->dynamic_injections.push_back(std::move(dynamic_injection));
  }

  return result;
}

const std::map<std::string, content_injection::StaticInjectionItem>&
ContentInjectionProvider::GetStaticContent() {
  return static_content_;
}

void ContentInjectionProvider::OnResourcesLoaded() {
  resources_->RemoveObserver(this);
  BuildStaticContent();
}

void ContentInjectionProvider::BuildStaticContent() {
  content_injection::Service* content_injection_service =
      content_injection::ServiceFactory::GetInstance()->GetForBrowserContext(
          context_);

  content_injection::mojom::JavascriptWorldInfoPtr world_info =
      content_injection::mojom::JavascriptWorldInfo::New();
  world_info->stable_id = kJavascriptWorldStableID;
  world_info->name = kJavascriptWorldName;
  javascript_world_id_ = content_injection_service->RegisterWorldForJSInjection(
      std::move(world_info));

  if (javascript_world_id_) {
    std::map<std::string, Resources::InjectableResource> injections =
        resources_->GetInjections();

    for (const auto& injection : injections) {
      auto emplace_result = static_content_.emplace(
          std::make_pair(std::string(kContentInjectionPrefix) + injection.first,
                         content_injection::StaticInjectionItem()));
      DCHECK(emplace_result.second);
      content_injection::StaticInjectionItem& item =
          emplace_result.first->second;
      item.content = injection.second.code;
      item.metadata.type = content_injection::mojom::ItemType::kJS;
      item.metadata.javascript_world_id =
          injection.second.use_main_world ? content::ISOLATED_WORLD_ID_GLOBAL
                                          : javascript_world_id_.value();
      item.metadata.run_time =
          content_injection::mojom::ItemRunTime::kDocumentStart;
    }
  }

  content_injection_service->AddProvider(this);
}

}  // namespace adblock_filter
