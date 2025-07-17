. inc/common.sh

require_debug_server

mysqld_additional_args="--innodb_undo_retention=9000 --innodb_redo_log_capacity=500M --enable_polarx_rpc=0"

backup_folder=${topdir}/backup_lizard_aync_commit
rm -rf ${backup_folder}
mkdir ${backup_folder}

start_server ${mysqld_additional_args}

echo "
create table t1 (id int, balance int);
INSERT INTO t1 VALUES (1, 1000);
SET GLOBAL innodb_buf_flush_list_now=ON;
SET GLOBAL innodb_log_checkpoint_now=ON;
SET GLOBAL innodb_checkpoint_disabled=true;
SET GLOBAL xa_detach_on_prepare=true;
SET GLOBAL innodb_page_cleaner_disabled_debug=true; " | $MYSQL $MYSQL_ARGS -Ns test

echo "
xa start 'ac_b1';
INSERT INTO t1 VALUES (1, 1000);
xa end 'ac_b1';
call dbms_xa.ac_prepare('ac_b1', '', 1, 2, 1, 2000);

xa start 'ac_b2';
INSERT INTO t1 VALUES (1, 1000);
xa end 'ac_b2';
call dbms_xa.ac_prepare('ac_b2', '', 1, 2, 2, 3000);
xa commit 'ac_b2';

xa start 'ac_b3';
INSERT INTO t1 VALUES (1, 1000);
xa end 'ac_b3';
call dbms_xa.ac_prepare('ac_b3', '', 1, 1, 1, 4000);
xa rollback 'ac_b3';

xa start 'ac_b4';
INSERT INTO t1 VALUES (1, 1000);
xa end 'ac_b4';
call dbms_xa.ac_prepare('ac_b4', '', 1, 1, 1, 5000);
xa rollback 'ac_b4';

xa start 'ac_b5';
INSERT INTO t1 VALUES (1, 1000);
xa end 'ac_b5';
call dbms_xa.ac_prepare('ac_b5', '', 1, 1, 1, 6000);
call dbms_xa.ac_commit('ac_b5', '', 1, 6000, '', 0, 0);

xa start 'ac_b6';
INSERT INTO t1 VALUES (1, 1000);
xa end 'ac_b6';
call dbms_xa.ac_prepare('ac_b6', '', 1, 1, 1, 7000);
call dbms_xa.ac_commit('ac_b6', '', 1, 8000, '', 0, 0);

xa start 'ac_b7';
xa end 'ac_b7';
call dbms_xa.prepare_with_trx_slot('ac_b7', '', 1);
" | $MYSQL $MYSQL_ARGS -Ns test

echo "
call dbms_xa.find_by_xid('ac_b1', '', 1);
call dbms_xa.find_by_xid('ac_b2', '', 1);
call dbms_xa.find_by_xid('ac_b3', '', 1);
call dbms_xa.find_by_xid('ac_b4', '', 1);
call dbms_xa.find_by_xid('ac_b5', '', 1);
call dbms_xa.find_by_xid('ac_b6', '', 1);
call dbms_xa.find_by_xid('ac_b7', '', 1);
" | $MYSQL $MYSQL_ARGS -Ns test 2>&1 | awk '{$4=""; $5=""; $NF=""; print $0}' | sed 's/  */ /g; s/^ //; s/ $//' | tee $topdir/expect.result

xtrabackup --backup --target-dir=${backup_folder} 2>&1 | tee $topdir/pxb.log
xtrabackup --prepare --target-dir=${backup_folder}

checksum1=`checksum_table test t1`
stop_server
rm -rf ${mysql_datadir}
xtrabackup --move-back --target-dir=${backup_folder}

start_server ${mysqld_additional_args}
checksum2=`checksum_table test t1`

vlog "Old checksum: $checksum1"
vlog "New checksum: $checksum2"

if [ "$checksum1" != "$checksum2" ]; then
  vlog "Checksums do not match"
  exit -1
fi

echo "
call dbms_xa.find_by_xid('ac_b1', '', 1);
call dbms_xa.find_by_xid('ac_b2', '', 1);
call dbms_xa.find_by_xid('ac_b3', '', 1);
call dbms_xa.find_by_xid('ac_b4', '', 1);
call dbms_xa.find_by_xid('ac_b5', '', 1);
call dbms_xa.find_by_xid('ac_b6', '', 1);
call dbms_xa.find_by_xid('ac_b7', '', 1);
" | $MYSQL $MYSQL_ARGS -Ns test 2>&1 | awk '{$4=""; $5=""; $NF=""; print $0}' | sed 's/  */ /g; s/^ //; s/ $//' | tee $topdir/actual.result

if diff -q "$topdir/actual.result" "$topdir/expect.result" > /dev/null; then
  vlog "check success !"
else
  vlog "check failed !"
  exit -1
fi

rm -rf ${backup_folder}
