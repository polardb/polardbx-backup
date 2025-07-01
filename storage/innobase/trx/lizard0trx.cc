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

/** @file trx/lizard0trx.cc
  Lizard transaction structure.

 Created 2020-08-27 by Jianwei.zhao
 *******************************************************/

#include "lizard0trx.h"
#include "lizard0cleanout.h"
#include "lizard0row.h"
#include "lizard0trx.h"
#include "lizard0undo.h"
#include "trx0trx.h"

#ifndef UNIV_HOTBACKUP
#include <sql_class.h>
#endif

namespace lizard {

/** Search from cache and overwrite the txn rec
 *
 * @param[in/out]   txn rec
 * @param[in/out]   txn lookup status
 *
 * @retval          cache hit or not */
bool trx_ccache_find(const trx_t *trx, txn_rec_t *txn_rec,
                     txn_status_t *txn_status) {
  if (trx) {
    return trx->ccache->find(txn_rec, txn_status);
  }
  return false;
}
/** Cache Commit Number if txn_rec was looked up.
 *
 * @param[in]	txn rec info that looked up
 * @param[in]	txn status */
void trx_ccache_insert(trx_t *trx, const txn_rec_t &txn_rec,
                       const txn_status_t &status) {
  if (trx) {
    trx->ccache->insert(txn_rec, status);
  }
}
/** Cache Commit Number after trx commit.
 *
 * @param[in]	Committed trx
 * @param[in]	Allocated commit number  */
void trx_ccache_insert(const trx_t *trx, bool serialised) {
  if (trx) {
    trx->ccache->insert(trx, serialised);
  }
}

/** Load min active trx id which is cached within trx struct. */
trx_id_t trx_load_min_active_tid(const trx_t *trx) {
  return trx->min_active_tid.load();
}

/** Allocate cleanout from trx context. */
void trx_cleanout_alloc(trx_t *trx) {
  ut_ad(trx->cleanout == nullptr);

  trx->cleanout = ut::new_withkey<Commit_cleanout>(
      ut::make_psi_memory_key(mem_key_row_cleanout));
  ut_ad(trx->cleanout != nullptr);
}

/** Free cleanout object. */
void trx_cleanout_free(trx_t *trx) {
  if (trx->cleanout) {
    ut::delete_(trx->cleanout);
    trx->cleanout = nullptr;
  }
}

/** Get the number of tcn entries for thread local. */
ulint thread_calc_ccache_entries() {
  if (srv_tcn_cache_level == NONE_LEVEL) return 0;

  return 128;
}

}  // namespace lizard
