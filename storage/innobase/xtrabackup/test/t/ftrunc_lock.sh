########################################################################
# Basic ftrunc lock tests
########################################################################

require_server_version_higher_than 8.0.31
MYSQLD_EXTRA_MY_CNF_OPTS="
innodb_file_per_table"

start_server

has_ftrunc_lock || skip_test "Requires ftrunc lock support"

sleep 3

# Create some test data instead of loading sakila
run_cmd $MYSQL $MYSQL_ARGS test <<EOF
CREATE TABLE t1 (id INT PRIMARY KEY, data VARCHAR(100)) ENGINE=InnoDB;
INSERT INTO t1 VALUES (1, 'test1'), (2, 'test2'), (3, 'test3');
CREATE TABLE t2 (id INT PRIMARY KEY, value INT) ENGINE=InnoDB;
INSERT INTO t2 VALUES (1, 100), (2, 200), (3, 300);
EOF


########################################################################
# Test case 1: Basic ftrunc lock functionality
# Test that ftrunc lock is acquired and released during backup
########################################################################

xtrabackup --backup --target-dir=$topdir/full_backup >$topdir/backup1.log 2>&1

# Verify that backup completed successfully
test -d $topdir/full_backup || die "Backup directory not created"
test -f $topdir/full_backup/xtrabackup_checkpoints || die "xtrabackup_checkpoints file not found"

# Verify that ftrunc lock was acquired and released
grep -q "Ftrunc lock acquired successfully" $topdir/backup1.log || \
    die "Ftrunc lock acquisition message not found in log"

########################################################################
# Test case 2: Test lock conflict scenario
# Part 1: Verify that xtrabackup fails when ftrunc lock is held by another session
# Part 2: Verify that --lock-ftrunc=0 bypasses lock conflict
########################################################################

rm -rf $topdir/full_backup2
rm -f $topdir/backup2.log

# Start a background MySQL session that acquires X lock on ftrunc
# This will block xtrabackup from acquiring S lock
($MYSQL $MYSQL_ARGS <<EOF
CALL dbms_lock.acquire_x_ftrunc();
SELECT SLEEP(3600);
EOF
) &
lock_holder_pid=$!

# Wait a bit for the lock to be acquired
sleep 2

# Part 1: Run xtrabackup with --lock-ftrunc enabled (default)
# This should fail because the lock is held by another session
run_cmd_expect_failure $XB_BIN $XB_ARGS --backup \
    --ftrunc-lock-timeout=5 \
    --ftrunc-lock-retry-count=0 \
    --target-dir=$topdir/full_backup2 >$topdir/backup2.log 2>&1

# Verify that backup failed
# Note: backup directory may be created even when backup fails, but xtrabackup_checkpoints should not exist
test ! -f $topdir/full_backup2/xtrabackup_checkpoints || die "Backup should have failed, but xtrabackup_checkpoints file exists"

# Part 2: Run xtrabackup with --lock-ftrunc=0 while lock is still held
# This should succeed because we're not trying to acquire the lock
rm -rf $topdir/full_backup2
rm -f $topdir/backup2.log

xtrabackup --backup --lock-ftrunc=0 \
    --target-dir=$topdir/full_backup2 >$topdir/backup2.log 2>&1

# Verify that backup succeeded even though lock is held
test -f $topdir/full_backup2/xtrabackup_checkpoints || die "xtrabackup_checkpoints file not found"

# Verify that ftrunc lock was NOT attempted
if grep -q "Failed to acquire ftrunc lock" $topdir/backup2.log; then
    die "Should not attempt to acquire ftrunc lock when --lock-ftrunc=0 is used"
fi

if grep -q "Ftrunc lock acquired successfully" $topdir/backup2.log; then
    die "Should not acquire ftrunc lock when --lock-ftrunc=0 is used"
fi

# Clean up: kill the background lock holder
kill $lock_holder_pid 2>/dev/null || true
wait $lock_holder_pid 2>/dev/null || true