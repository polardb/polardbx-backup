. inc/common.sh

require_server_version_higher_than 8.0.27
require_debug_server
require_debug_pxb_version

# validate_cached_key=true, should fetch key from KMS/Agent
# if cached key != remote key, error will be thrown

# Define keyring_args for RDS keyring plugin
keyring_args="--keyring_rds_kms_agent_cmd=${MYSQL_BASEDIR}/bin/kms_agent_mock  --keyring_rds_validate_cached_key=true"

# Define mysqld extra my.cnf options
MYSQLD_EXTRA_MY_CNF_OPTS="
early-plugin-load=keyring_rds.so
keyring_rds_kms_agent_cmd=${MYSQL_BASEDIR}/bin/kms_agent_mock"

# Start the database
start_server

# Create encrypted table and insert data
mysql test <<EOF
SET GLOBAL innodb_checkpoint_disabled = 0;
SET GLOBAL innodb_page_cleaner_disabled_debug = 0;
SET GLOBAL innodb_log_checkpoint_now = 1;
CALL dbms_keyring.generate_key();
CREATE TABLE t_enc (
    id INT PRIMARY KEY,
    val VARCHAR(100)
) ENCRYPTION='Y';
INSERT INTO t_enc VALUES (1, 'kms-test1');
INSERT INTO t_enc VALUES (2, 'kms-test3');
INSERT INTO t_enc VALUES (3, 'kms-test5');
EOF

# Export data before backup to variable
before_data=$(mysql test -N -e "SELECT * FROM t_enc ORDER BY id;")

innodb_wait_for_flush_all

backup_and_restore test

# Export data after restore to variable
after_data=$(mysql test -N -e "SELECT * FROM t_enc ORDER BY id;")

# Compare data
if [ "$before_data" = "$after_data" ]; then
    vlog "Data is consistent. KMS encryption backup and restore test PASSED."
else
    vlog "Data is inconsistent. KMS encryption backup and restore test FAILED."
    vlog "Before: $before_data"
    vlog "After: $after_data"
    exit 1
fi

stop_server