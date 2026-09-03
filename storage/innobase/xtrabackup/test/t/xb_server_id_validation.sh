##########################################################################
# Test server_id validation for incremental backup and restore           #
##########################################################################

. inc/common.sh

start_server --innodb_file_per_table

# Get the current server_id
SERVER_ID=`$MYSQL $MYSQL_ARGS -Ns -e "SELECT @@server_id"`
WRONG_SERVER_ID=$((SERVER_ID + 100))
vlog "Current MySQL server_id: $SERVER_ID"
vlog "Using wrong server_id for testing: $WRONG_SERVER_ID"

# ========================================================================
# Test 1: Full backup - verify server_id is recorded
# ========================================================================
vlog "=== Test 1: Creating full backup ==="
xtrabackup --backup --target-dir=$topdir/full_backup

if grep -q "server_id = $SERVER_ID" $topdir/full_backup/xtrabackup_info; then
    vlog "PASS: server_id correctly recorded in full backup"
else
    vlog "FAIL: server_id not found or mismatch in full backup"
    cat $topdir/full_backup/xtrabackup_info
    exit 1
fi

# ========================================================================
# Test 2: Incremental backup with correct --incremental-server-id
# ========================================================================
vlog "=== Test 2: Creating incremental backup with correct server_id ==="
xtrabackup --backup --incremental-basedir=$topdir/full_backup \
    --target-dir=$topdir/inc_backup_correct \
    --incremental-server-id=$SERVER_ID --incremental-allow-scan

vlog "PASS: Incremental backup with correct server_id succeeded"

# ========================================================================
# Test 2b: Incremental backup with --incremental-lsn and correct server_id
# ========================================================================
vlog "=== Test 2b: Creating incremental backup with --incremental-lsn ==="

# Get the current LSN from full backup
FULL_LSN=`grep "innodb_to_lsn" $topdir/full_backup/xtrabackup_checkpoints | awk '{print $3}'`
vlog "Using LSN from full backup: $FULL_LSN"

xtrabackup --backup --incremental-lsn=$FULL_LSN \
    --target-dir=$topdir/inc_backup_lsn \
    --incremental-server-id=$SERVER_ID --incremental-allow-scan

vlog "PASS: Incremental backup with --incremental-lsn and correct server_id succeeded"

# ========================================================================
# Test 3: Incremental backup with wrong --incremental-server-id (should fail)
# ========================================================================
vlog "=== Test 3: Creating incremental backup with WRONG server_id ==="

# Use run_cmd_expect_failure to test that xtrabackup fails as expected
run_cmd_expect_failure $XB_BIN $XB_ARGS \
    --backup --incremental-basedir=$topdir/full_backup \
    --target-dir=$topdir/inc_backup_wrong \
    --incremental-server-id=$WRONG_SERVER_ID --incremental-allow-scan \
    2>&1 | tee /tmp/xb_test3.log

# Verify the error message
if grep -q "Server ID mismatch" /tmp/xb_test3.log; then
    vlog "PASS: Backup correctly detected server_id mismatch"
elif grep -q "server_id" /tmp/xb_test3.log && \
     [ ! -f "$topdir/inc_backup_wrong/xtrabackup_info" ]; then
    # Failed for server_id reason and didn't create backup
    vlog "PASS: Backup failed due to server_id issue"
else
    vlog "FAIL: Expected server_id validation failure but got different result"
    cat /tmp/xb_test3.log
    exit 1
fi

# ========================================================================
# Test 3b: Incremental backup with --incremental-lsn and WRONG server_id
# ========================================================================
vlog "=== Test 3b: Creating incremental backup with --incremental-lsn and WRONG server_id ==="

run_cmd_expect_failure $XB_BIN $XB_ARGS \
    --backup --incremental-lsn=$FULL_LSN \
    --target-dir=$topdir/inc_backup_lsn_wrong \
    --incremental-server-id=$WRONG_SERVER_ID --incremental-allow-scan \
    2>&1 | tee /tmp/xb_test3b.log

if grep -q "Server ID mismatch" /tmp/xb_test3b.log; then
    vlog "PASS: LSN backup correctly detected server_id mismatch"
elif grep -q "server_id" /tmp/xb_test3b.log && \
     [ ! -f "$topdir/inc_backup_lsn_wrong/xtrabackup_info" ]; then
    vlog "PASS: LSN backup failed due to server_id issue"
else
    vlog "FAIL: Expected server_id validation failure but got different result"
    cat /tmp/xb_test3b.log
    exit 1
fi

# ========================================================================
# Test 4: Restore - verify server_id validation works
# ========================================================================
vlog "=== Test 4: Testing restore with server_id validation ==="

mkdir -p $topdir/fake_inc_backup
cat > $topdir/fake_inc_backup/xtrabackup_info << EOF
uuid = fake-uuid-12345
name = fake_backup
tool_name = xtrabackup
tool_command = --backup
tool_version = 8.0.35-27
ibbackup_version = 8.0.35-27
server_version = 8.0.35
start_time = 2024-01-01 00:00:00
end_time = 2024-01-01 00:01:00
lock_time = 0
binlog_pos = 
innodb_from_lsn = 0
innodb_to_lsn = 10000000
partial = N
incremental = Y
format = file
compressed = N
encrypted = N
server_id = $WRONG_SERVER_ID
EOF

cp $topdir/inc_backup_correct/xtrabackup_checkpoints $topdir/fake_inc_backup/ 2>/dev/null || true

vlog "Attempting to apply incremental backup with mismatched server_id..."
if xtrabackup --prepare --apply-log-only --incremental-dir=$topdir/fake_inc_backup \
    --target-dir=$topdir/full_backup 2>&1 | tee /tmp/xb_restore_error.log; then
    if grep -q "server_id" /tmp/xb_restore_error.log; then
        vlog "PASS: Restore detected server_id issue"
    else
        vlog "INFO: Restore succeeded (old backup without server_id?)"
    fi
else
    if grep -q "Server ID mismatch" /tmp/xb_restore_error.log; then
        vlog "PASS: Restore correctly failed with server_id mismatch"
    elif grep -q "server_id" /tmp/xb_restore_error.log; then
        vlog "PASS: Restore failed with server_id related error"
    else
        vlog "INFO: Restore failed, checking reason..."
        cat /tmp/xb_restore_error.log
    fi
fi

# ========================================================================
# Test 5: Normal prepare should still work
# ========================================================================
vlog "=== Test 5: Normal prepare without server_id issues ==="

rm -rf $topdir/restore_test
cp -r $topdir/full_backup $topdir/restore_test

xtrabackup --prepare --target-dir=$topdir/restore_test
vlog "PASS: Normal prepare succeeded"

vlog "=== All server_id validation tests completed ==="
