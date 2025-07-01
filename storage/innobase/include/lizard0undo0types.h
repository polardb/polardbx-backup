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

/** @file include/lizard0undo0types.h
  Lizard transaction undo and purge types.

 Created 2020-04-02 by Jianwei.zhao
 *******************************************************/

#ifndef lizard0undo0types_h
#define lizard0undo0types_h

#include "sql/handler.h"

#include "trx0types.h"

#include "lizard0cmmt0types.h"
#include "lizard0txn0service.h"
#include "lizard0txn0slot0types.h"
#include "lizard0txn0slot0uba0types.h"

#include "komodo0service.h"

struct trx_rseg_t;
struct trx_undo_t;
struct dict_index_t;

/**
  Lizard transaction system undo format:

  At the end of undo log header history node:

  8 bytes     SCN number
  8 bytes     UTC time

  Those two option will be included into all INSERT/UPDATE/TXN undo
  log header.


  Start from undo log old header, txn_undo will be different with trx_undo:

  1) txn undo : flag + reserved space

  2) trx undo : XA + GTID

  As the optional info, those will be controlled by TRX_UNDO_FLAGS.

     0x01 TRX_UNDO_FLAG_XID
     0x02 TRX_UNDO_FLAG_GTID
     0x80 TRX_UNDO_FLAG_TXN
*/


/** Those will exist all kinds of undo log header*/
/*-------------------------------------------------------------*/
/** Size of scn within undo log header */
#define TRX_UNDO_SCN_LEN 8

/** Size of UTC within undo log header */
#define TRX_UNDO_UTC_LEN 8

/** Size of UBA within undo log header */
#define TRX_UNDO_UBA_LEN 8

/** Special simulate space id for slot address. */
constexpr ulint SLOT_SPACE_NUM_FAKE = 0;

/** TXN can never asssign from TRX_SYS_SPACE. So SLOT_SPACE_ID_FAKE == 0 is
considered as sepcial slot address. */
constexpr ulint SLOT_SPACE_ID_FAKE = 0;

/** Special simulate page no for slot address. */
constexpr ulint SLOT_PAGE_NO_FAKE = 0;

/**------------------------------------------------------------------------*/
/** SLOT OFFSET:: Temporary table record */
constexpr ulint SLOT_OFFSET_TEMP_TAB_REC = (ulint)0xFFFF;

/** SLOT OFFSET:: Dynamic metadata table record */
constexpr ulint SLOT_OFFSET_DYNAMIC_METADATA = (ulint)0xFFFF - 1;

/** SLOT OFFSET:: Log_ddl table record */
constexpr ulint SLOT_OFFSET_LOG_DDL = (ulint)0xFFFF - 2;

/** SLOT OFFSET:: Index record */
constexpr ulint SLOT_OFFSET_DICT_REC = (ulint)0xFFFF - 3;

/** SLOT OFFSET:: UBA offset for no_redo insert/update undo. */
constexpr ulint SLOT_OFFSET_NO_REDO = (ulint)0xFFFF - 4;

/** SLOT OFFSET:: Index UBA that upgraded from old version. */
constexpr ulint SLOT_OFFSET_INDEX_UPGRADE = (ulint)0xFFFF - 5;

/** Lowest offset for all special cases. */
constexpr ulint SLOT_OFFSET_LIMIT = SLOT_OFFSET_INDEX_UPGRADE;

/** Please update limit value to minval from 0xFFFF. */
static_assert(SLOT_OFFSET_LIMIT + 5 == SLOT_OFFSET_TEMP_TAB_REC,
              "Please update limit.");

/** The struct of transaction undo for UBA */
struct txn_undo_ptr_t {
  // XID will be actively and explicitly initialized
  txn_undo_ptr_t() : rseg(nullptr), txn_undo(nullptr), xid_for_hash() {}
  /** Rollback segment in txn space */
  trx_rseg_t *rseg;
  /* transaction undo log segment */
  trx_undo_t *txn_undo;
  /** XID that is used to map rseg, and also will be persisted in TXN undo */
  XID xid_for_hash;
};

#endif  // lizard0undo0types_h
