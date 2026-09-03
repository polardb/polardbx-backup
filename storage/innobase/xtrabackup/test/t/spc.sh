. inc/common.sh

require_debug_server

function wait_until_no_task()
{
  while true; do
      COUNT=$($MYSQL $MYSQL_ARGS -sN -e \
          "SELECT COUNT(1) FROM information_schema.processlist WHERE info IS NOT NULL AND info NOT LIKE '%information_schema.processlist%';")

      if [ "$COUNT" -eq 0 ]; then
          echo "all queries finished"
          break
      fi

      echo "running queries: $COUNT"
      sleep 1
    done
}

mysqld_additional_args="--innodb_buffer_pool_size=1G --innodb_redo_log_capacity=1G --enable_polarx_rpc=0"

backup_folder=${topdir}/backup_spc
rm -rf ${backup_folder}
mkdir ${backup_folder}

start_server ${mysqld_additional_args}

# -----------------------------------------------------------------------
# Setup: Create table with SPC index (non-unique secondary index on
# DYNAMIC row format satisfies can_spc() -- mirrors DN feature_spc_dd_consistent)
# -----------------------------------------------------------------------
$MYSQL $MYSQL_ARGS -Ns test <<'EOF'
set global opt_index_format_spc_enabled = ON;

CREATE TABLE t1 (
  id  INT NOT NULL AUTO_INCREMENT PRIMARY KEY,
  c   VARCHAR(120) NOT NULL DEFAULT '',
  d   INT,
  KEY idx_c (c),
  KEY idx_d (d)
) ENGINE=InnoDB ROW_FORMAT=DYNAMIC;

DELIMITER $$
CREATE PROCEDURE FillData(IN in_count INT)
BEGIN
  DECLARE counter INT DEFAULT 1;
  WHILE counter <= in_count DO
    REPLACE INTO t1 (c, d)
    VALUES (CONCAT(REPEAT('x', 100), FLOOR(RAND() * 100000)),
            FLOOR(RAND() * 100000));
    SET counter = counter + 1;
  END WHILE;
END$$
DELIMITER ;

DELIMITER $$
CREATE PROCEDURE DoDML(IN in_count INT)
BEGIN
  DECLARE counter INT DEFAULT 1;
  WHILE counter <= in_count DO
    SET @rand_id = FLOOR(RAND() * 1000) + 1;

    DELETE FROM t1 WHERE id = @rand_id;

    REPLACE INTO t1 (id, c, d)
    VALUES (@rand_id,
            CONCAT(REPEAT('y', 100), FLOOR(RAND() * 100000)),
            FLOOR(RAND() * 100000));

    SET @rand_id2 = FLOOR(RAND() * 1000) + 1;
    UPDATE IGNORE t1 SET c = CONCAT(REPEAT('z', 100), FLOOR(RAND() * 100000))
      WHERE id = @rand_id2;

    SET @rand_id3 = FLOOR(RAND() * 1000) + 1;
    UPDATE IGNORE t1 SET d = FLOOR(RAND() * 100000)
      WHERE id = @rand_id3;

    SET counter = counter + 1;
  END WHILE;
END$$
DELIMITER ;
EOF

THREAD_COUNT=10
vlog "Filling Data..."
for ((i=0; i<THREAD_COUNT; i++)); do
  $MYSQL $MYSQL_ARGS -Ns test -e "CALL FillData(1000);" &
done

wait_until_no_task
vlog "Fill Data Finished"

# -----------------------------------------------------------------------
# Disable checkpoint + page cleaner to ensure dirty pages exist in redo
# during backup (mirrors panda.sh checkpoint-disabled pattern)
# -----------------------------------------------------------------------
$MYSQL $MYSQL_ARGS -Ns test <<'EOF'
SET GLOBAL innodb_buf_flush_list_now = ON;
SET GLOBAL innodb_log_checkpoint_now = ON;
SET GLOBAL innodb_checkpoint_disabled = true;
SET GLOBAL innodb_page_cleaner_disabled_debug = true;
EOF

vlog "Doing concurrent DML during backup..."
for ((i=0; i<THREAD_COUNT; i++)); do
  $MYSQL $MYSQL_ARGS -Ns test -e "CALL DoDML(500);" &
done

wait_until_no_task
vlog "DML Finished"

# -----------------------------------------------------------------------
# Backup + Prepare
# -----------------------------------------------------------------------
xtrabackup --backup --target-dir=${backup_folder} --core-file 2>&1 | tee $topdir/spc_xb.log
xtrabackup --prepare --target-dir=${backup_folder}

# -----------------------------------------------------------------------
# Verify: checksum must match between SPC index and PRIMARY KEY
# (mirrors DN feature_spc_rollback / feature_spc_redo checksum pattern)
# -----------------------------------------------------------------------
checksum_spc=`$MYSQL $MYSQL_ARGS -sN test -e \
  "SELECT BIT_XOR(CRC32(CONCAT_WS(',', id, c, d))) FROM t1 FORCE INDEX (idx_c);"`
checksum_pk=`$MYSQL $MYSQL_ARGS -sN test -e \
  "SELECT BIT_XOR(CRC32(CONCAT_WS(',', id, c, d))) FROM t1 FORCE INDEX (PRIMARY);"`
count_before=`$MYSQL $MYSQL_ARGS -sN test -e "SELECT COUNT(*) FROM t1 FORCE INDEX (PRIMARY);"`

stop_server
rm -rf ${mysql_datadir}
xtrabackup --move-back --target-dir=${backup_folder}

start_server ${mysqld_additional_args}

checksum_spc_after=`$MYSQL $MYSQL_ARGS -sN test -e \
  "SELECT BIT_XOR(CRC32(CONCAT_WS(',', id, c, d))) FROM t1 FORCE INDEX (idx_c);"`
checksum_pk_after=`$MYSQL $MYSQL_ARGS -sN test -e \
  "SELECT BIT_XOR(CRC32(CONCAT_WS(',', id, c, d))) FROM t1 FORCE INDEX (PRIMARY);"`
count_after=`$MYSQL $MYSQL_ARGS -sN test -e "SELECT COUNT(*) FROM t1 FORCE INDEX (PRIMARY);"`

vlog "Before restore -- SPC index checksum: $checksum_spc, PK checksum: $checksum_pk, rows: $count_before"
vlog "After  restore -- SPC index checksum: $checksum_spc_after, PK checksum: $checksum_pk_after, rows: $count_after"

# SPC index must be consistent with PK before restore
if [ "$checksum_spc" != "$checksum_pk" ]; then
  vlog "FAILED: SPC index checksum does not match PK checksum before restore"
  exit 1
fi

# SPC index must be consistent with PK after restore
if [ "$checksum_spc_after" != "$checksum_pk_after" ]; then
  vlog "FAILED: SPC index checksum does not match PK checksum after restore"
  exit 1
fi

# Row count must be preserved
if [ "$count_before" != "$count_after" ]; then
  vlog "FAILED: Row count changed after restore (before=$count_before, after=$count_after)"
  exit 1
fi

# Overall data consistency: PK checksum before == PK checksum after
if [ "$checksum_pk" != "$checksum_pk_after" ]; then
  vlog "FAILED: PK checksum changed after restore"
  exit 1
fi

vlog "All checksums OK"

rm -rf ${backup_folder}
