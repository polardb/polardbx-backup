############################################################################
# Verify the enc_checksum bridge wired through xtrabackup:
#   Phase 1: backup-my.cnf carries innodb_verify_enc_checksum from the
#            live server (the InnoDB-side gate consumed by --prepare).
#   Phase 2: prepare with --innodb_verify_enc_checksum=ON and the
#            enc_checksum_corrupt_ciphertext_byte fault triggers the
#            "enc_checksum detected checksum mismatch" error log.
#   Phase 3: same fault with --innodb_verify_enc_checksum=OFF must NOT
#            route through the enc_checksum log path.
############################################################################

. inc/common.sh

require_server_version_higher_than 8.0.27
require_debug_server
require_debug_pxb_version

# keyring_args is needed during --prepare so XB can fetch keys standalone.
keyring_args="--keyring_rds_kms_agent_cmd=${MYSQL_BASEDIR}/bin/kms_agent_mock"

MYSQLD_EXTRA_MY_CNF_OPTS="
early-plugin-load=keyring_rds.so
keyring_rds_kms_agent_cmd=${MYSQL_BASEDIR}/bin/kms_agent_mock"

start_server

# Skip when the enc_checksum bridge is not active on the server side.
# enc_checksum_active is a SHOW STATUS hook over Enc_checksum_is_active(),
# so it is true iff the plugin registered its real implementation (not the
# noop stub). Without it Phase 2's enc_checksum-specific log path cannot
# fire even with --innodb_verify_enc_checksum=ON.
bridge_active=$(mysql -N -e \
    "SHOW GLOBAL STATUS LIKE 'enc_checksum_active'" 2>/dev/null \
    | awk '{print $2}')
if [ "$bridge_active" != "ON" ]; then
    skip_test "enc_checksum bridge is not active on the server"
fi

mysql test <<EOF
CALL dbms_keyring.generate_key();
CREATE TABLE t_enc (
    id INT PRIMARY KEY,
    pad LONGBLOB
) ENCRYPTION='Y';
INSERT INTO t_enc VALUES (1, REPEAT('a', 65536)),
                         (2, REPEAT('b', 65536)),
                         (3, REPEAT('c', 65536));
EOF

innodb_wait_for_flush_all

############################################################################
# Phase 1: clean backup; verify enc_checksum flags propagate to backup-my.cnf
############################################################################
backup_p1=$topdir/backup_phase1
rm -rf $backup_p1
xtrabackup --backup --target-dir=$backup_p1

if ! grep -q '^innodb_verify_enc_checksum=' $backup_p1/backup-my.cnf; then
    cat $backup_p1/backup-my.cnf
    die "Phase 1: innodb_verify_enc_checksum not propagated to backup-my.cnf"
fi
vlog "Phase 1 OK: innodb_verify_enc_checksum propagated to backup-my.cnf"

############################################################################
# Phase 2: prepare with verify=ON + fault injection
#          -> expect "enc_checksum detected checksum mismatch" in log
#
# enc_checksum_corrupt_ciphertext_byte fires once per process lifetime
# (see os0enc.cc), so a fresh backup tree is used for each prepare phase
# to keep them independent.
############################################################################
backup_p2=$topdir/backup_phase2
rm -rf $backup_p2
xtrabackup --backup --target-dir=$backup_p2

prepare_log_p2=$topdir/prepare_p2.log
$XB_BIN $XB_ARGS --prepare --target-dir=$backup_p2 ${keyring_args} \
    --innodb_verify_enc_checksum=ON \
    --debug=d,enc_checksum_corrupt_ciphertext_byte \
    > $prepare_log_p2 2>&1 \
    || vlog "Phase 2: prepare exited non-zero (expected under fault injection)"

if ! grep -q "enc_checksum detected checksum mismatch" $prepare_log_p2; then
    cat $prepare_log_p2
    die "Phase 2: expected 'enc_checksum detected checksum mismatch' with verify=ON"
fi
vlog "Phase 2 OK: enc_checksum mismatch logged when verify=ON"

############################################################################
# Phase 3: prepare with verify=OFF + fault injection
#          -> the same fault must NOT route through enc_checksum logging
############################################################################
backup_p3=$topdir/backup_phase3
rm -rf $backup_p3
xtrabackup --backup --target-dir=$backup_p3

prepare_log_p3=$topdir/prepare_p3.log
$XB_BIN $XB_ARGS --prepare --target-dir=$backup_p3 ${keyring_args} \
    --innodb_verify_enc_checksum=OFF \
    --debug=d,enc_checksum_corrupt_ciphertext_byte \
    > $prepare_log_p3 2>&1 \
    || vlog "Phase 3: prepare exited non-zero (expected under fault injection)"

if grep -q "enc_checksum detected checksum mismatch" $prepare_log_p3; then
    cat $prepare_log_p3
    die "Phase 3: enc_checksum mismatch should NOT log when verify=OFF"
fi
vlog "Phase 3 OK: enc_checksum path not taken when verify=OFF"

stop_server
