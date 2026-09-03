/*****************************************************************************

Copyright (c) 2013, 2020, Alibaba and/or its affiliates. All Rights Reserved.

This program is free software; you can redistribute it and/or modify it under
the terms of the GNU General Public License, version 2.0, as published by the
Free Software Foundation.

This program is also distributed with certain software (including but not
limited to OpenSSL) that is licensed under separate terms, as designated in a
particular file or component or in included license documentation. The authors
of MySQL hereby grant you an additional permission to link the program and
your derivative works with the separately licensed software that they have
included with MySQL.

This program is distributed in the hope that it will be useful, but WITHOUT
ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
FOR A PARTICULAR PURPOSE. See the GNU General Public License, version 2.0,
for more details.

You should have received a copy of the GNU General Public License along with
this program; if not, write to the Free Software Foundation, Inc.,
51 Franklin St, Fifth Floor, Boston, MA 02110-1301  USA

*****************************************************************************/

/** @file include/lizard0undo0retent.h
  Lizard undo retention.

 Created 2020-04-02 by Jianwei.zhao
 *******************************************************/

#ifndef lizard0undo0retent_h
#define lizard0undo0retent_h

#include "sql/ut/komodo0lazy0exec.h"

#include "univ.i"
#include "ut0mutex.h"
#include "page0size.h"

#include "lizard0gcs0service.h"
#include "lizard0cmmt0types.h"
#include "lizard0ut.h"

struct SYS_VAR;

#ifdef UNIV_PFS_MUTEX
/* Lizard undo retention start mutex PFS key */
extern mysql_pfs_key_t undo_retention_mutex_key;
#endif

namespace lizard {

/** Retention time of txn undo data in seconds. */
extern ulong txn_retention_time;

/** TXN will be retained for a period of time after the database is restarted */
extern ib_time_system_us_t server_start_time_for_txn;

extern ulint srv_undo_retention_time_in_seconds;      // in seconds
extern ulint srv_undo_retention_space_limit_in_mb;    // in MiB
extern ulint srv_undo_retention_space_reserve_in_mb;  // in MiB

extern int undo_retention_check_space_limit(THD *thd, SYS_VAR *var, void *save,
                                            struct st_mysql_value *value);

extern int undo_retention_check_space_reserve(THD *thd, SYS_VAR *var,
                                              void *save,
                                              struct st_mysql_value *value);

extern void undo_retention_parameter_on_update(THD *, SYS_VAR *, void *var_ptr,
                                               const void *save);

class Retention {
 public:
  virtual ~Retention() {}

  /**
    Return true if advance purge.
  */
  virtual bool advance_purge(const commit_order_t &ommt) {
    return false;
  }

  /**
    Return true if block purge.
  */
  virtual bool block_purge(const commit_order_t &ommt) {
    return false;
  }
};

class Time_retention : public Retention {
 public:
  virtual bool block_purge(const commit_order_t &ommt) override;
};

class Space_retention : public Retention {
 public:
  Space_retention() : m_txn_used_in_mb(0) {}

  virtual bool advance_purge(const commit_order_t &ommt) override;

  virtual bool block_purge(const commit_order_t &ommt) override;

  void refresh();

 private:
  std::atomic<ulint> m_txn_used_in_mb;
};

class GCN_retention : public Retention {
 public:
  GCN_retention() : m_retention_gcn(0) {}

  virtual bool advance_purge(const commit_order_t &ommt) override;

  void refresh(gcn_t);

  gcn_t get() const;

 private:
  std::atomic<gcn_t> m_retention_gcn;
};

class Freezer_retention : public Retention {
 public:
  virtual bool block_purge(const commit_order_t &ommt) override;
};

/*
  Undo retention controller.
*/
class Undo_manager {
 public:
  static Undo_manager &instance() {
    static Undo_manager instance;
    return instance;
  }

  void init();

  void destory();

  /* Collect latest undo space sizes */
  void refresh_stat_data();

  void refresh_retention_gcn(gcn_t retention_gcn);

  gcn_t get_retention_gcn() const;

  /**
    Decide whether to block purge or not.
    @param[in]  ommt  the commit order info of the next undo to be purged

    @return true if can be purged.
  */
  bool can_purge(const commit_order_t &ommt);

 private:
  Undo_manager &operator=(const Undo_manager &) = delete;
  Undo_manager (const Undo_manager &) = delete;
  Undo_manager();
  ~Undo_manager();

 private:
  std::vector<Retention *> m_retention_vec;

  Space_retention *m_space_retention;

  GCN_retention *m_gcn_retention;
};

/**
  Check if the txn retention time has been satisfied.
  If the retention time has been satisfied, the txn undo has been retained for
  the required period as defined by txn_retention_time.

  @param[in]  utc        utc on txn to be checked

  @retval     true if the txn retention satisfied
*/
extern bool txn_retention_satisfied(utc_t utc);

}  // namespace lizard
   //
#endif

