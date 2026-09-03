#
# Test: xtrabackup prepare should fail when encrypted tablespace cannot be decrypted
# and there are uncommitted transactions that need rollback.
#
# This tests the fix for the "undo case" where:
# - Encrypted table has NO redo records in backup range (redo flushed + checkpoint advanced)
# - But has uncommitted transactions that need rollback
# - Without the fix, prepare would silently skip rollback and return success (exit 0)
# - With the fix, prepare should fail with exit 1
#

. inc/common.sh

require_server_version_higher_than 8.0.27
require_debug_server
require_debug_pxb_version

# Use keyring_rds plugin with kms_agent_mock
keyring_args="--keyring_rds_kms_agent_cmd=${MYSQL_BASEDIR}/bin/kms_agent_mock"

MYSQLD_EXTRA_MY_CNF_OPTS="
early-plugin-load=keyring_rds.so
keyring_rds_kms_agent_cmd=${MYSQL_BASEDIR}/bin/kms_agent_mock"

start_server

# Create encrypted table
mysql test <<EOF
CALL dbms_keyring.generate_key();
CREATE TABLE t_enc (
    id INT PRIMARY KEY,
    val VARCHAR(100)
) ENCRYPTION='Y';
INSERT INTO t_enc VALUES (1, 'data1'), (2, 'data2');
EOF

# Wait for initial data to be flushed
innodb_wait_for_flush_all

# Start an uncommitted transaction in background
# The SLEEP keeps the connection open and transaction uncommitted
mysql test <<EOF &
START TRANSACTION;
INSERT INTO t_enc VALUES (3, 'uncommitted_data');
SELECT SLEEP(10000);
EOF
uncommitted_pid=$!

# Wait for the transaction to be active and verify it exists in INNODB_TRX
vlog "Waiting for uncommitted transaction to be active..."
while true; do
    trx_count=$(mysql -N -e "SELECT COUNT(*) FROM INFORMATION_SCHEMA.INNODB_TRX WHERE trx_state='RUNNING'" 2>/dev/null)
    if [ "$trx_count" -ge 1 ]; then
        break
    fi
    sleep 1
done
vlog "Found $trx_count running transaction(s)"

# Force flush dirty pages and advance checkpoint
# This ensures the redo for the uncommitted transaction is flushed
# and checkpoint is advanced past it
mysql -e "SET GLOBAL innodb_buf_flush_list_now=ON"
sleep 1
mysql -e "SET GLOBAL innodb_log_checkpoint_now=ON"
sleep 1

# Take backup with correct kms_agent
xtrabackup --backup --target-dir=$topdir/backup ${keyring_args}

# Verify the transaction is still running after backup
trx_count=$(mysql -N -e "SELECT COUNT(*) FROM INFORMATION_SCHEMA.INNODB_TRX WHERE trx_state='RUNNING'" 2>/dev/null)
if [ "$trx_count" -lt 1 ]; then
    vlog "Error: Uncommitted transaction is no longer active after backup"
    exit 1
fi
vlog "Uncommitted transaction is still active after backup"

# Kill the uncommitted transaction
kill -SIGKILL $uncommitted_pid 2>/dev/null || true
wait $uncommitted_pid 2>/dev/null || true

stop_server

# Prepare with WRONG/MISSING kms_agent - should fail
# We use a non-existent kms_agent path to simulate the missing keyring scenario
vlog "Testing prepare with missing/invalid kms_agent..."
run_cmd_expect_failure $XB_BIN $XB_ARGS --prepare --target-dir=$topdir/backup \
    --keyring_rds_kms_agent_cmd=/nonexistent/kms_agent

# Verify the error message contains expected content
if ! grep -q "Failed to decrypt" $OUTFILE; then
    vlog "Error: Expected 'Failed to decrypt' message not found in output"
    cat $OUTFILE
    exit 1
fi

vlog "Test passed: prepare correctly failed when encrypted tablespace cannot be decrypted"

# Cleanup
rm -rf $topdir/backup