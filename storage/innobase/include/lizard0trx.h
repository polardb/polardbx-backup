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

/** @file include/lizard0trx.h
  Lizard transaction structure.

 Created 2020-08-27 by Jianwei.zhao
 *******************************************************/

#ifndef lizard0trx_h
#define lizard0trx_h

#include "trx0types.h"

#include "lizard0cmmt0cache.h"
#include "lizard0txn0rec.h"
#include "lizard0undo0types.h"

namespace lizard {

constexpr trx_id_t TRX_ID_FAKE_FOR_RLOG_INS = 1;

/** Alloc cleanout cursors. */
extern void trx_cleanout_alloc(trx_t *trx);

/** Free cleanout cursors. */
extern void trx_cleanout_free(trx_t *trx);

/** Load min active trx id which is cached within trx struct. */
extern trx_id_t trx_load_min_active_tid(const trx_t *trx);

/** Search from cache and overwrite the txn rec
 *
 * @param[in/out]   txn rec
 * @param[in/out]   txn lookup status
 *
 * @retval          cache hit or not */
extern bool trx_ccache_find(const trx_t *trx, txn_rec_t *txn_rec,
                            txn_status_t *txn_status);

/** Cache Commit Number if txn_rec was looked up.
 *
 * @param[in]	txn rec info that looked up
 * @param[in]	txn status */
extern void trx_ccache_insert(trx_t *trx, const txn_rec_t &txn_rec,
                              const txn_status_t &status);
/** Cache Commit Number after trx commit.
 *
 * @param[in]	Committed trx
 * @param[in]	Allocated commit number  */
extern void trx_ccache_insert(const trx_t *trx, bool serialised);

/** Get the number of tcn entries for thread local. */
extern ulint thread_calc_ccache_entries();

}  // namespace lizard

#endif
