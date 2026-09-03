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

/** @file include/lizard0trx0types.h
  Lizard transaction structure.

 Created 2020-08-27 by Jianwei.zhao
 *******************************************************/

#ifndef lizard0trx0types_h
#define lizard0trx0types_h

#include "lizard0cmmt0types.h"
#include "lizard0trx0purge0types.h"

#include "trx0types.h"

namespace lizard {

/** Rsegs which are put into history list when commit. */
class commit_rsegs_t {
 public:
  commit_rsegs_t() : m_scn(SCN_NULL), m_stored(false), m_rsegs(SCN_NULL) {}

  virtual ~commit_rsegs_t() {}

  void store_null() {
    m_scn = SCN_NULL;
    m_stored = false;
    m_rsegs.store_null();
  }

  bool is_null() const { return m_rsegs.is_null(); }

  void store(trx_rseg_t *rseg) {
    ut_ad(!rseg->is_txn);

    m_rsegs.insert(rseg);
    m_stored = true;
  }

  /** submit purge rseg when commit. */
  void submit(scn_t scn);

 private:
  /** Commit scn. */
  scn_t m_scn;
  /** Has purge rseg */
  bool m_stored;
  /** For purge system. */
  purge_rsegs_t m_rsegs;
};

}  // namespace lizard
#endif
