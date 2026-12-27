// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#ifndef COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULES_INDEX_MANAGER_H_
#define COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULES_INDEX_MANAGER_H_

#include <string>

#include "base/cancelable_callback.h"
#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "components/ad_blocker/content/index/adblock_rules_index.h"
#include "components/ad_blocker/core/adblock_rule_manager_impl.h"

namespace content {
class BrowserContext;
}

namespace flatbuffers {
struct String;
}

namespace adblock_filter {
class RuleService;

class RulesIndexManager : public RuleManager::Observer {
 public:
  using RulesIndexChangedCallback = base::RepeatingClosure;
  using RulesIndexLoadedCallback = base::RepeatingClosure;
  using RulesBufferReadFailCallback =
      base::RepeatingCallback<void(uint32_t source_id)>;

  static constexpr base::FilePath::StringViewType kIndexFileName =
      FILE_PATH_LITERAL("Index");

  RulesIndexManager(content::BrowserContext* context,
                    RuleManagerImpl* rule_manager,
                    std::optional<std::string> index_checksum,
                    RulesIndexChangedCallback rules_index_change_callback,
                    RulesIndexLoadedCallback rules_index_loaded_callback,
                    scoped_refptr<base::SequencedTaskRunner> file_task_runner);
  ~RulesIndexManager() override;
  RulesIndexManager(const RulesIndexManager&) = delete;
  RulesIndexManager& operator=(const RulesIndexManager&) = delete;

  void Shutdown();

  std::optional<std::string> index_checksum() const { return index_checksum_; }

  const std::optional<RulesIndex>& rules_index() const { return rules_index_; }

 private:
  struct RuleSourceProperties {
    std::string last_seen_checksum;
    BlockingCategories last_seen_categories;
    scoped_refptr<RuleBufferHolder> rules_buffer;
    base::CancelableOnceCallback<void(std::optional<std::string>)>
        on_read_callback;
  };

  bool HasReadsInProgress();

  // Implementing RuleManager::Observer
  void OnRuleSourceUpdated(const RuleSource& rule_source) override;
  void OnRuleSourceRemoved(uint32_t source_id) override;

  void HandleRuleSourceChange(const RuleSourceImpl& rule_source);

  void OnRulesRead(uint32_t source_id,
                   const std::string& checksum,
                   std::optional<std::string> rules_buffer);

  RulesIndex::IndexRulesSources MakeIndexSources() const;
  void RebuildIndex();
  void ReadIndex(std::optional<std::string> checksum);
  void OnIndexRead(std::optional<std::string> index_buffer);

  base::raw_ptr<RuleManagerImpl> rule_manager_;
  base::FilePath rules_list_folder_;

  std::map<uint32_t, RuleSourceProperties> rule_source_properties_;

  base::CancelableOnceCallback<void(std::optional<std::string>)> on_index_read_;

  bool is_rebuilding_ = false;
  bool rebuild_pending_ = false;
  bool initial_load_done_ = false;
  std::optional<std::string> index_checksum_;
  std::optional<RulesIndex> rules_index_;
  int index_read_fail_count_ = 0;

  RulesIndexChangedCallback rules_index_change_callback_;
  RulesIndexLoadedCallback rules_index_loaded_callback_;

  scoped_refptr<base::SequencedTaskRunner> file_task_runner_;

  base::WeakPtrFactory<RulesIndexManager> weak_factory_{this};
};

}  // namespace adblock_filter

#endif  // COMPONENTS_AD_BLOCKER_CONTENT_ADBLOCK_RULES_INDEX_MANAGER_H_
