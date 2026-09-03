########################################################################
# Test that --prepare --export is temporarily disabled and returns error
########################################################################

. inc/common.sh

start_server

# Create a simple table and insert data
run_cmd $MYSQL $MYSQL_ARGS test <<EOF
CREATE TABLE t1(a INT PRIMARY KEY) ENGINE=InnoDB;
INSERT INTO t1 VALUES (1), (2), (3);
EOF

# Take a backup
xtrabackup --backup --target-dir=$topdir/backup --datadir=$mysql_datadir

# Prepare without --export should succeed
xtrabackup --prepare --target-dir=$topdir/backup

# Prepare with --export should fail
run_cmd_expect_failure $XB_BIN $XB_ARGS --prepare --export \
    --target-dir=$topdir/backup

vlog "--prepare --export correctly rejected as expected."
