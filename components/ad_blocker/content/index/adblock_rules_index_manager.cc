// Copyright (c) 2019 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/content/index/adblock_rules_index_manager.h"

#include <utility>

#include "base/files/file_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "components/ad_blocker/content/index/adblock_rules_index.h"
#include "components/ad_blocker/content/index/adblock_rules_index_builder.h"
#include "components/ad_blocker/content/index/index_utils.h"
#include "components/ad_blocker/core/utils.h"
#include "content/public/browser/browser_context.h"
#include "vivaldi/components/ad_blocker/content/index/flat/adblock_rules_index_generated.h"

namespace adblock_filter {

namespace {

constexpr int kMaxIndexReadFailAllowed = 3;

enum class BufferType {
  kRulesList = 0,
  kIndex,
};

std::optional<std::string> GetRuleBufferFromFile(
    const base::FilePath& buffer_path,
    BufferType buffer_type,
    const std::string& checksum) {
  std::string buffer_contents;
  base::ReadFileToString(buffer_path, &buffer_contents);

  std::string version_header;
  switch (buffer_type) {
    case BufferType::kRulesList:
      version_header = GetRulesListVersionHeader();
      break;
    case BufferType::kIndex:
      version_header = GetIndexVersionHeader();
      break;
  }

  if (!base::StartsWith(buffer_contents, version_header,
                        base::CompareCase::SENSITIVE)) {
    return std::nullopt;
  }

  // Strip the header from |buffer_contents|.
  buffer_contents.erase(0, version_header.size());

  auto buffer =
      base::span(reinterpret_cast<const uint8_t*>(buffer_contents.data()),
                 buffer_contents.size());

  // Copy of the default values taken by the flatbuffers::Verifier constructor
  constexpr int kFlatBufferVerifierDefaultMaxDepth = 64;
  constexpr int kFlatBufferVerifierDefaultMaxTables = 2000000;

  // Large indexes can go a bit above the default limit. Rising the limit by two
  // orders of magnitude for those should be safe
  constexpr int kMaxTablesForIndex = kFlatBufferVerifierDefaultMaxTables * 100;

  flatbuffers::Verifier verifier(
      buffer.data(), buffer.size(), kFlatBufferVerifierDefaultMaxDepth,
      buffer_type == BufferType::kIndex ? kMaxTablesForIndex
                                        : kFlatBufferVerifierDefaultMaxTables);
  if (checksum != CalculateBufferChecksum(buffer))
    return std::nullopt;

  switch (buffer_type) {
    case BufferType::kRulesList:
      return flat::VerifyRulesListBuffer(verifier)
                 ? std::make_optional(buffer_contents)
                 : std::nullopt;
    case BufferType::kIndex:
      return flat::VerifyRulesIndexBuffer(verifier)
                 ? std::make_optional(buffer_contents)
                 : std::nullopt;
  }
}

bool IsDisabledSource(const RuleSource& rule_source) {
  return rule_source.GetEnabledForCategories().empty() ||
         rule_source.GetReadResult() ==
             RuleSource::ReadResult::kFileUnsupported;
}
}  // namespace

RulesIndexManager::RulesIndexManager(
    content::BrowserContext* context,
    RuleManagerImpl* rule_manager,
    std::optional<std::string> index_checksum,
    RulesIndexChangedCallback rules_index_change_callback,
    RulesIndexLoadedCallback rules_index_loaded_callback,
    scoped_refptr<base::SequencedTaskRunner> file_task_runner)
    : rule_manager_(rule_manager),
      rules_list_folder_(context->GetPath().Append(GetAdBlockerFolderName())),
      rules_index_change_callback_(rules_index_change_callback),
      rules_index_loaded_callback_(rules_index_loaded_callback),
      file_task_runner_(file_task_runner) {
  rule_manager_->AddObserver(this);

  for (const auto& [rule_source_id, rule_source] :
       rule_manager->rule_sources()) {
    if (!IsDisabledSource(rule_source)) {
      HandleRuleSourceChange(rule_source);
    }
  }

  if (!index_checksum) {
    // We don't have an index yet, or the last attempt to rebuild it failed.
    // Do one rebuild attempt now.
    initial_load_done_ = true;
    RebuildIndex();
  } else {
    // Since we are using a sequenced task runner, by scheduling this read last,
    // it completes after all the sources read. By the same reasoning,
    // OnIndexRead will also be called after the last OnRulesRead call.
    ReadIndex(std::move(*index_checksum));
  }
}

RulesIndexManager::~RulesIndexManager() = default;

void RulesIndexManager::Shutdown() {
  rule_manager_->RemoveObserver(this);
  rules_index_loaded_callback_.Reset();
  rules_index_change_callback_.Reset();
}

bool RulesIndexManager::HasReadsInProgress() {
  if (!initial_load_done_) {
    return true;
  }
  for (const auto& [rule_source_id, rule_source_properties] :
       rule_source_properties_) {
    if (!rule_source_properties.on_read_callback.IsCancelled()) {
      return true;
    }
  }
  return false;
}

void RulesIndexManager::OnRuleSourceUpdated(const RuleSource& rule_source) {
  if (IsDisabledSource(rule_source)) {
    // For the purpose of the index, a rule source that's fully disabled is the
    // same as a removed one.
    OnRuleSourceRemoved(rule_source.GetId());

    return;
  }

  if (rule_source.IsFetching())
    return;

  HandleRuleSourceChange(rule_manager_->rule_sources().at(rule_source.GetId()));
}

void RulesIndexManager::OnRuleSourceRemoved(uint32_t source_id) {
  if (!rule_source_properties_.contains(source_id)) {
    return;
  }
  rule_source_properties_.erase(source_id);

  index_read_fail_count_ = 0;

  RebuildIndex();
}

void RulesIndexManager::HandleRuleSourceChange(
    const RuleSourceImpl& rule_source) {
  if (!rule_source.checksum()) {
    // If the source was added, it had a checksum before, and it's not expected
    // that it would lose it without being explicitly removed.
    CHECK(!rule_source_properties_.contains(rule_source.GetId()));
    return;
  }

  index_read_fail_count_ = 0;

  CHECK(rule_source.checksum() && !IsDisabledSource(rule_source));
  RuleSourceProperties& properties =
      rule_source_properties_.try_emplace(rule_source.GetId()).first->second;
  bool should_read = properties.last_seen_checksum != *rule_source.checksum();
  bool should_rebuild =
      properties.last_seen_categories != rule_source.GetEnabledForCategories();

  properties.last_seen_checksum = *rule_source.checksum();
  properties.last_seen_categories = rule_source.GetEnabledForCategories();

  if (!should_read && !should_rebuild) {
    return;
  }

  if (!should_read) {
    RebuildIndex();
    return;
  }

  properties.on_read_callback.Reset(base::BindOnce(
      &RulesIndexManager::OnRulesRead, weak_factory_.GetWeakPtr(),
      rule_source.GetId(), *rule_source.checksum()));

  file_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&GetRuleBufferFromFile,
                     rules_list_folder_.AppendASCII(
                         base::NumberToString(rule_source.GetId())),
                     BufferType::kRulesList, *rule_source.checksum()),
      properties.on_read_callback.callback());
}

void RulesIndexManager::OnRulesRead(uint32_t source_id,
                                    const std::string& checksum,
                                    std::optional<std::string> rules_buffer) {
  // This callback would not have run if the properties had been removed
  RuleSourceProperties& rule_source_properties =
      rule_source_properties_.at(source_id);

  // This callback should have been cancelled otherwise
  CHECK(rule_source_properties.last_seen_checksum == checksum);

  if (!rules_buffer) {
    // Stop tracking it until it's been recompiled.
    rule_source_properties_.erase(source_id);
    // If we had a rules buffer for this source already, keep it for now.
    rule_manager_->OnCompiledRulesReadFailed(source_id);
    return;
  }

  rule_source_properties.rules_buffer = base::MakeRefCounted<RuleBufferHolder>(
      source_id, std::move(*rules_buffer), checksum);

  RebuildIndex();
}

RulesIndex::IndexRulesSources RulesIndexManager::MakeIndexSources() const {
  RulesIndex::IndexRulesSources index_rule_sources;
  for (const auto& [rule_source_id, rule_source_properties] :
       rule_source_properties_) {
    index_rule_sources[rule_source_id] = {
        .rules_buffer = rule_source_properties.rules_buffer,
        .enabled_for_categories = rule_source_properties.last_seen_categories};
  }

  return index_rule_sources;
}

void RulesIndexManager::OnIndexRead(std::optional<std::string> index_buffer) {
  initial_load_done_ = true;
  std::optional<RulesIndex> new_index;
  if (index_buffer) {
    new_index = RulesIndex::CreateInstance(MakeIndexSources(),
                                           std::move(*index_buffer));
  }

  // Note: The index ignores any rule sources that were provided in
  // index_rule_sources, but not used by the index. They are a sign that new
  // sources were added while the index was being read, but those sources
  // themselves have not completed reading. They will cause an index rebuild
  // soon enoug.

  if (!new_index) {
    // If some rule sources changed while we read the index, they will trigger a
    // rebuild when ready. Otherwise the index was presumably corrupted. Try
    // rebuilding it up to three times.
    if (!HasReadsInProgress() &&
        ++index_read_fail_count_ < kMaxIndexReadFailAllowed) {
      RebuildIndex();
    }
    return;
  }

  index_read_fail_count_ = 0;

  rules_index_.swap(new_index);

  if (rules_index_loaded_callback_) {
    rules_index_loaded_callback_.Run();
  }
}

void RulesIndexManager::RebuildIndex() {
  if (HasReadsInProgress()) {
    // We have some rule sources still being read, so bail out for now. A
    // rebuild will be tried again whenever a source finishes reading.
    return;
  }

  on_index_read_.Cancel();

  if (is_rebuilding_) {
    // Avoid queing a rebuild on the task runner while we wait for the previous
    // one. Instead, just note that a new rebuild must be queued when the
    // previous one completes. This avoids a situation where multiple state
    // changes in quick succession each queue a rebuild on the task runner,
    // causing them to accumulate.
    rebuild_pending_ = true;
    return;
  }
  is_rebuilding_ = true;

  file_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&BuildAndSaveIndex, MakeIndexSources(),
                     rules_list_folder_.Append(kIndexFileName)),
      base::BindOnce(&RulesIndexManager::ReadIndex,
                     weak_factory_.GetWeakPtr()));
}

void RulesIndexManager::ReadIndex(std::optional<std::string> checksum) {
  is_rebuilding_ = false;
  if (rebuild_pending_) {
    rebuild_pending_ = false;
    RebuildIndex();
    return;
  }

  index_checksum_ = std::move(checksum);
  if (rules_index_change_callback_) {
    rules_index_change_callback_.Run();
  }

  if (!index_checksum_) {
    // Saving failed. This can only happen if writing to the file failed, so
    // it's unlikely that just retrying will solve the issue, so we just abort
    // here.
    return;
  }

  on_index_read_.Reset(base::BindOnce(&RulesIndexManager::OnIndexRead,
                                      weak_factory_.GetWeakPtr()));
  file_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&GetRuleBufferFromFile,
                     rules_list_folder_.Append(kIndexFileName),
                     BufferType::kIndex, *index_checksum_),
      on_index_read_.callback());
}

}  // namespace adblock_filter
