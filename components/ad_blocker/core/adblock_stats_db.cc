// Copyright (c) 2025 Vivaldi Technologies AS. All rights reserved

#include "components/ad_blocker/core/adblock_stats_db.h"

#include "base/files/file_util.h"
#include "base/logging.h"
#include "base/strings/to_string.h"
#include "base/time/time.h"
#include "components/ad_blocker/core/adblock_stats_data_impl.h"
#include "sql/database.h"
#include "sql/recovery.h"
#include "sql/statement.h"
#include "sql/transaction.h"

namespace adblock_filter {

namespace {

static constexpr base::cstring_view kAdBlockStatsTableName = "adblock_stats";

// AdBlock Stats Metadata keys
constexpr std::string_view kStatsMetadataReportingStart = "reporting_start";

// Metadata table version - update when table schemas are changed.
const int kStatsDatabaseVersionNumber = 1;

void AddMetadataKeys(sql::MetaTable& meta_table) {
  std::string reporting_start;
  if (!meta_table.GetValue(kStatsMetadataReportingStart, &reporting_start)) {
    meta_table.SetValue(kStatsMetadataReportingStart,
                        base::ToString(base::Time::Now()));
  }
}

bool CreateSchema(sql::Database* db) {
  static constexpr base::cstring_view kSqlCreateStatsTable =
      "CREATE TABLE IF NOT EXISTS adblock_stats"
      " (host_name VARCHAR NOT NULL,"
      " origin_host VARCHAR NOT NULL,"
      " time INTEGER NOT NULL,"
      " type INTEGER NOT NULL)";
  if (!db->Execute(kSqlCreateStatsTable)) {
    LOG(ERROR) << "Failed to create schema for " << kAdBlockStatsTableName;
    return false;
  }

  static constexpr base::cstring_view kSqlDeleteOldIndexHostOnStatsTable =
      "DROP INDEX IF EXISTS adblock_stats_host_index";
  if (!db->Execute(kSqlDeleteOldIndexHostOnStatsTable)) {
    LOG(ERROR) << "Failed to drop old index for " << kAdBlockStatsTableName;
  }

  static constexpr base::cstring_view kSqlDeleteOldIndexOriginOnStatsTable =
      "DROP INDEX IF EXISTS adblock_stats_origin_index";
  if (!db->Execute(kSqlDeleteOldIndexOriginOnStatsTable)) {
    LOG(ERROR) << "Failed to drop old index for " << kAdBlockStatsTableName;
  }

  static constexpr base::cstring_view kSqlCreateIndexHostOnStatsTable =
      "CREATE INDEX IF NOT EXISTS adblock_stats_host_type_time_index ON "
      "adblock_stats (host_name, type, time ASC)";
  if (!db->Execute(kSqlCreateIndexHostOnStatsTable)) {
    LOG(ERROR) << "Failed to create index for " << kAdBlockStatsTableName;
    return false;
  }

  static constexpr base::cstring_view kSqlCreateIndexOriginOnStatsTable =
      "CREATE INDEX IF NOT EXISTS adblock_stats_origin_type_time_index ON "
      "adblock_stats (origin_host, type, time ASC)";
  if (!db->Execute(kSqlCreateIndexOriginOnStatsTable)) {
    LOG(ERROR) << "Failed to create index for " << kAdBlockStatsTableName;
    return false;
  }

  static constexpr base::cstring_view kSqlCreateIndexTypeOnStatsTable =
      "CREATE INDEX IF NOT EXISTS adblock_stats_type_time_index ON "
      "adblock_stats (type, time ASC)";
  if (!db->Execute(kSqlCreateIndexTypeOnStatsTable)) {
    LOG(ERROR) << "Failed to create index for " << kAdBlockStatsTableName;
    return false;
  }

  return true;
}

bool InitTables(sql::Database* db, sql::MetaTable& meta_table) {
  sql::Transaction transaction(db);
  if (!transaction.Begin())
    return false;

  if (!meta_table.Init(db, kStatsDatabaseVersionNumber,
                       kStatsDatabaseVersionNumber)) {
    return false;
  }

  if (!CreateSchema(db))
    return false;

  // Fail init when the compatable version number is bigger that we're
  // expecting. This should not happen unless Vivaldi is downgraded in the
  // future.
  if (meta_table.GetCompatibleVersionNumber() > kStatsDatabaseVersionNumber)
    return false;

  if (!transaction.Commit())
    return false;

  AddMetadataKeys(meta_table);
  return true;
}

// Adds a new AdBlock entry to the data base.
void AddEntryToDatabase(sql::Database* db,
                        std::string_view host_name,
                        std::string_view origin_host,
                        base::Time now,
                        RuleSource::Purpose purpose) {
  // Adds the new entry.
  static constexpr base::cstring_view kSqlInsert =
      "INSERT INTO adblock_stats"
      " (host_name, origin_host, time, type)"
      " VALUES (?, ?, ?, ?)";

  sql::Statement statement_insert(
      db->GetCachedStatement(SQL_FROM_HERE, kSqlInsert));
  statement_insert.BindString(0, host_name);
  statement_insert.BindString(1, origin_host);
  statement_insert.BindInt64(2, (now - base::Time()).InMicroseconds());
  statement_insert.BindInt(3, std::to_underlying(purpose));
  statement_insert.Run();
}

void LoadMetadata(sql::MetaTable& meta_table, StatsDataImpl* stats_data) {
  std::string reporting_start;
  if (meta_table.GetValue(kStatsMetadataReportingStart, &reporting_start)) {
    base::Time time;
    if (base::Time::FromString(reporting_start.c_str(), &time)) {
      stats_data->SetReportingStart(time);
    }
  }
}

template <StatsDataImpl::EntryType type>
constexpr base::cstring_view GetStatsSqlForPurpose() {
  if constexpr (type == StatsDataImpl::EntryType::kBlockedHost) {
    return R"(
      SELECT host_name, type, count_per_type, count_per_host
      FROM (
        SELECT host_name, type, COUNT(*) AS count_per_type
          FROM adblock_stats
          WHERE time > ? AND time < ?
          GROUP BY host_name, type) NATURAL JOIN (
        SELECT host_name, COUNT(*) AS count_per_host
          FROM adblock_stats
          WHERE time > ? AND time < ?
          GROUP BY host_name)
      ORDER BY count_per_host DESC, host_name, type)";
  }
  if constexpr (type == StatsDataImpl::EntryType::KBlockedForDomain) {
    return R"(
      SELECT origin_host, type, count_per_type, count_per_host
      FROM (
        SELECT origin_host, type, COUNT(*) AS count_per_type
          FROM adblock_stats
          WHERE time > ? AND time < ?
          GROUP BY origin_host, type) NATURAL JOIN (
        SELECT origin_host, COUNT(*) AS count_per_host
          FROM adblock_stats
          WHERE time > ? AND time < ?
          GROUP BY origin_host)
      ORDER BY count_per_host DESC, origin_host, type)";
  }
  static_assert(true, "Unknown EntryType");
}

template <StatsDataImpl::EntryType type>
void GetStatsDataFromDatabase(sql::Database* db,
                              StatsDataImpl* stats_data,
                              base::Time begin_time,
                              base::Time end_time) {
  constexpr base::cstring_view query = GetStatsSqlForPurpose<type>();

  sql::Statement statement(db->GetUniqueStatement(query));
  statement.BindInt64(0, (begin_time - base::Time()).InMicroseconds());
  statement.BindInt64(1, (end_time - base::Time()).InMicroseconds());
  statement.BindInt64(2, (begin_time - base::Time()).InMicroseconds());
  statement.BindInt64(3, (end_time - base::Time()).InMicroseconds());

  StatsData::Entry current_entry;
  while (statement.Step()) {
    const std::string& host = statement.ColumnString(0);
    if (host != current_entry.host) {
      if (!current_entry.host.empty()) {
        stats_data->AddEntry(current_entry, type);
      }
      current_entry = StatsData::Entry{.total_count = statement.ColumnInt64(3),
                                       .host = host};
    }
    int purpose = statement.ColumnInt(1);

    if (purpose >= std::to_underlying(RuleSource::Purpose::kFirst) &&
        purpose <= std::to_underlying(RuleSource::Purpose::kLast))
      current_entry.counts[RuleSource::Purpose(statement.ColumnInt(1))] =
          statement.ColumnInt64(2);
  }

  if (!current_entry.host.empty()) {
    stats_data->AddEntry(current_entry, type);
  }
}

}  // namespace

StatsDatabase::StatsDatabase(const base::FilePath& path) : db_file_path_(path) {
  DETACH_FROM_SEQUENCE(sequence_checker_);
}

StatsDatabase::~StatsDatabase() {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
}

bool StatsDatabase::InitDatabase() {
  if (db_init_status_ == InitStatus::kSuccess)
    return true;

  db_ = std::make_unique<sql::Database>(sql::DatabaseOptions(),
                                        sql::Database::Tag("AdBlockStats"));

  if (!db_->has_error_callback()) {
    db_->set_error_callback(base::BindRepeating(
        &StatsDatabase::DatabaseErrorCallback, base::Unretained(this)));
  }

  base::File::Error err;
  if (!base::CreateDirectoryAndGetError(db_file_path_.DirName(), &err)) {
    LOG(ERROR) << "Cannot init adblock stats data database dir: " << err;
    HandleInitializationFailure();
    return false;
  }

  if (!db_->Open(db_file_path_)) {
    LOG(ERROR) << "Failed to open adblock stats data database "
               << db_file_path_;
    HandleInitializationFailure();
    return false;
  }

  if (!InitTables(db_.get(), meta_table_)) {
    LOG(ERROR) << "Failed to create adblock stats tables";
    HandleInitializationFailure();
    return false;
  }

  db_init_status_ = InitStatus::kSuccess;
  return true;
}

void StatsDatabase::DatabaseErrorCallback(int extended_error,
                                          sql::Statement* stmt) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  // Attempt to recover a corrupt database, if it is eligible to be recovered.
  if (sql::Recovery::RecoverIfPossible(
          db_.get(), extended_error,
          sql::Recovery::Strategy::kRecoverWithMetaVersionOrRaze)) {
    // Signal the test-expectation framework that the
    // error was handled.
    std::ignore = sql::Database::IsExpectedSqliteError(extended_error);
    return;
  }

  if (!sql::Database::IsExpectedSqliteError(extended_error))
    LOG(ERROR) << db_->GetErrorMessage();

  // Consider the database closed if we did not attempt to recover so we did not
  // produce further errors.
  db_init_status_ = InitStatus::kFailure;
}

void StatsDatabase::HandleInitializationFailure() {
  db_.reset();
  db_init_status_ = InitStatus::kFailure;
}

void StatsDatabase::AddEntry(const GURL& url,
                             const std::string& origin_host,
                             base::Time now,
                             RuleSource::Purpose purpose) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  DCHECK(url.has_host());
  if (!InitDatabase()) {
    return;
  }

  AddEntryToDatabase(db_.get(), url.host(), origin_host, now, purpose);
}

void StatsDatabase::ClearStatsData(base::Time begin_time, base::Time end_time) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!InitDatabase()) {
    return;
  }

  sql::Transaction transaction(db_.get());
  if (!transaction.Begin()) {
    LOG(ERROR) << "Cannot begin transaction.";
    return;
  }

  static constexpr base::cstring_view kDeleteSql =
      "DELETE FROM adblock_stats WHERE time >= ? and time <= ?";

  sql::Statement deleteDataStatement(
      db_->GetCachedStatement(SQL_FROM_HERE, kDeleteSql));
  deleteDataStatement.BindInt64(0,
                                (begin_time - base::Time()).InMicroseconds());
  deleteDataStatement.BindInt64(1, (end_time - base::Time()).InMicroseconds());
  deleteDataStatement.Run();

  static constexpr base::cstring_view kCheckForRowsSql =
      "SELECT * FROM adblock_stats LIMIT 1";

  sql::Statement checkForRowsStatement(
      db_->GetCachedStatement(SQL_FROM_HERE, kCheckForRowsSql));
  if (!checkForRowsStatement.Step() && checkForRowsStatement.Succeeded()) {
    meta_table_.SetValue(kStatsMetadataReportingStart,
                         base::ToString(base::Time::Now()));
  }
  transaction.Commit();
}

std::unique_ptr<StatsDataImpl> StatsDatabase::GetStatsData(
    base::Time begin_time,
    base::Time end_time) {
  DCHECK_CALLED_ON_VALID_SEQUENCE(sequence_checker_);
  if (!InitDatabase()) {
    return nullptr;
  }

  auto stats_data = std::make_unique<StatsDataImpl>();

  GetStatsDataFromDatabase<StatsDataImpl::EntryType::kBlockedHost>(
      db_.get(), stats_data.get(), begin_time, end_time);
  GetStatsDataFromDatabase<StatsDataImpl::EntryType::KBlockedForDomain>(
      db_.get(), stats_data.get(), begin_time, end_time);

  constexpr base::cstring_view get_totals_sql = R"(
    SELECT type, COUNT(*) AS count
    FROM adblock_stats
    WHERE time > ? AND time < ?
    GROUP BY type ORDER BY type)";

  sql::Statement statement(db_->GetUniqueStatement(get_totals_sql));
  statement.BindInt64(0, (begin_time - base::Time()).InMicroseconds());
  statement.BindInt64(1, (end_time - base::Time()).InMicroseconds());

  while (statement.Step()) {
    int purpose = statement.ColumnInt(0);

    if (purpose >= std::to_underlying(RuleSource::Purpose::kFirst) &&
        purpose <= std::to_underlying(RuleSource::Purpose::kLast))
      stats_data->SetTotal(RuleSource::Purpose(statement.ColumnInt(0)),
                           statement.ColumnInt64(1));
  }

  LoadMetadata(meta_table_, stats_data.get());

  return stats_data;
}

}  // namespace adblock_filter
