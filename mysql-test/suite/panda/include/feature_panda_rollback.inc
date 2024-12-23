--source include/have_debug.inc
--source include/skip_flashback_area.inc


create table t1 (id int primary key, c1 int, c2 int,c3 int DEFAULT NULL, unique key(c1), key(c2), unique key(c3));
let $t1_id = query_get_value("SELECT TABLE_ID FROM INFORMATION_SCHEMA.INNODB_TABLES WHERE NAME='test/t1'","TABLE_ID",1);
let $c1_id = query_get_value("SELECT INDEX_ID FROM INFORMATION_SCHEMA.INNODB_INDEXES WHERE TABLE_ID=$t1_id AND NAME='c1'","INDEX_ID",1);
let $c3_id = query_get_value("SELECT INDEX_ID FROM INFORMATION_SCHEMA.INNODB_INDEXES WHERE TABLE_ID=$t1_id AND NAME='c3'","INDEX_ID",1);
set global innodb_purge_stop_now=ON;
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
--let $num_panda_c1_ignored=0
--let $num_panda_c3_ignored=0
--let $num_clustered_ignored=0

connection default;
--echo ######################### insert and rollback ####################################
--echo #
--echo # insert and rollback
delete from t1;
begin;
insert into t1(id,c1,c2) values (1, 1, 100);
insert into t1(id,c1,c2) values (2, NULL, 100);
insert into t1(id,c1,c2) values (3, 3, 100);
insert into t1(id,c1,c2) values (4, NULL, 100);
insert into t1(id,c1,c2) values (5, 5, 100);
insert into t1(id,c1,c2) values (6, NULL, 100);
insert into t1(id,c1,c2) values (7, 7, 100);
insert into t1(id,c1,c2) values (8, NULL, 100);
insert into t1(id,c1,c2) values (9, 9, 100);
rollback;
insert into t1(id,c1,c2) values(1,NULL,100);
insert into t1(id,c1,c2) values(2,2,100);
select id,c1 from t1 force index(c1);

--echo #
--echo # insert and rollback (caused by failure of reporting undo)
delete from t1;
--source suite/innodb/include/force_purge.inc
set debug="+d,ib_panda_index_report_undo_fail";
set global innodb_dbug_panda_index_id=0;
--error ER_UNDO_RECORD_TOO_BIG
insert into t1(id,c1,c2) values (1,1,100);
--eval set global innodb_dbug_panda_index_id=$c3_id
--error ER_UNDO_RECORD_TOO_BIG
insert into t1(id,c1,c2) values (1,NULL,100);
--eval set global innodb_dbug_panda_index_id=$c3_id
--error ER_UNDO_RECORD_TOO_BIG
insert into t1(id,c1,c2) values (1,100,NULL);

select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set debug="-d,ib_panda_index_report_undo_fail";

--echo #
--echo # insert and rollback. Kill mysqld after btree operations and before rollback done
--echo # After restart, the transaction will be rolled back again.
--echo # We should guarantee the Idempotence of rollback.
--echo # ib_panda_after_undo_ins
delete from t1;
--source suite/innodb/include/force_purge.inc
connection default;
begin;
insert into t1 values (1, 1, 100, 1000);
set debug_sync = 'ib_panda_after_undo_ins signal s1 wait_for s2';
--send rollback;
 
connection con1;
set debug_sync='now wait_for s1';
# Just guarantee the redo logs in rollback is persistent by committing an irrelevant transaction.
insert into t1(id,c1,c2) values (9999, 9999, 9999);
 
--let $restart_parameters=restart:--debug=d,pause_rollback_on_recovery
--source include/kill_and_restart_mysqld.inc
--let $restart_parameters=
connection default;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connect(default,localhost,root,,test);
insert into t1 values (2, 10, 100, 1000); # c3 should be duplicate, but insert succeed.
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set global debug='-d,pause_rollback_on_recovery';
sleep 3;
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
 
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c3 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c3
--let $num_panda_c3_ignored = `SELECT $num_panda_c3_ignored+1`
--let $assert_count = $num_panda_c3_ignored
--source include/assert_grep.inc
 
--echo # ib_clust_after_undo_ins
delete from t1;
--source suite/innodb/include/force_purge.inc
begin;
insert into t1 values (1, 1, 100, 1000);
set debug_sync = 'ib_clust_after_undo_ins signal s1 wait_for s2';
--send rollback;
 
connection con1;
set debug_sync='now wait_for s1';
# Just guarantee the redo logs in rollback is persistent by committing an irrelevant transaction.
insert into t1(id,c1,c2) values (9999, 9999, 9999);
 
--let $restart_parameters=restart:--debug=d,pause_rollback_on_recovery
--source include/kill_and_restart_mysqld.inc
--let $restart_parameters=
connection default;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connect(default,localhost,root,,test);
insert into t1 values (1, 1, 100, 1000); # primary/c1/c3 should be duplicate, but insert succeed.
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set global debug='-d,pause_rollback_on_recovery';
sleep 3;
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
 
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c3 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c3
--let $num_panda_c3_ignored = `SELECT $num_panda_c3_ignored+1`
--let $assert_count = $num_panda_c3_ignored
--source include/assert_grep.inc
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c1 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c1
--let $num_panda_c1_ignored = `SELECT $num_panda_c1_ignored+1`
--let $assert_count = $num_panda_c1_ignored
--source include/assert_grep.inc
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check cluster undo record has been ignored
--let $assert_select = Ignore clust undo record due to not find a record that matching roll_ptr, table_name=test/t1
--let $num_clustered_ignored = `SELECT $num_clustered_ignored+1`
--let $assert_count = $num_clustered_ignored
--source include/assert_grep.inc
 
--echo ######################### insert by modify and rollback ####################################
--echo #
--echo # insert by modify and rollback(don't delete the delete marked record)
delete from t1;
--source suite/innodb/include/force_purge.inc
set global innodb_purge_stop_now=ON;
insert into t1(id,c1,c2) values (1, 10, 100);
delete from t1 where id = 1;
begin;
insert into t1(id,c1,c2) values (2, 10, 100);
select id,c1 from t1 force index(c1);
rollback;
select id,c1 from t1 force index(c1);
set global innodb_purge_run_now=ON;

--echo #
--echo # insert by modify and rollback(delete the delete marked record)
delete from t1;
--source suite/innodb/include/force_purge.inc
set global innodb_purge_stop_now=ON;
insert into t1(id,c1,c2) values (1, 10, 100);
delete from t1 where id = 1;
begin;
insert into t1(id,c1,c2) values (2, 10, 100);
select id,c1 from t1 force index(c1);
--source suite/innodb/include/force_purge.inc
--sleep 3
rollback;
select id,c1 from t1 force index(c1);
set global innodb_purge_run_now=ON;

--echo #
--echo # insert by modify and rollback (caused by failure of reporting undo)
delete from t1;
--source suite/innodb/include/force_purge.inc
set global innodb_purge_stop_now=ON;
insert into t1(id,c1,c2) values (1, 10, 100);
delete from t1 where id = 1;
begin;
set debug="+d,ib_panda_index_report_undo_fail";
set global innodb_dbug_panda_index_id=0;
--error ER_UNDO_RECORD_TOO_BIG
insert into t1(id,c1,c2) values (2, 10, 100);
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set debug="-d,ib_panda_index_report_undo_fail";

set global innodb_purge_stop_now=ON;
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1(id,c1,c2) values (1, 10, 100);
delete from t1 where id = 1;
begin;
set debug="+d,ib_panda_index_report_undo_fail";
--eval set global innodb_dbug_panda_index_id=$c3_id
--error ER_UNDO_RECORD_TOO_BIG
insert into t1(id,c1,c2) values (2, 10, 100);
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set debug="-d,ib_panda_index_report_undo_fail";

set global innodb_purge_run_now=ON;

--echo #
--echo # insert by modify and rollback. Kill mysqld after btree operations and before rollback done
--echo # After restart, the transaction will be rolled back again.
--echo # We should guarantee the Idempotence of rollback.
--echo # ib_panda_after_undo_mod
delete from t1;
--source suite/innodb/include/force_purge.inc
set global innodb_purge_stop_now=ON;
insert into t1 values (1, 10, 100,1000);
delete from t1 where id = 1;
connection default;
begin;
insert into t1 values (2, 10, 100,1000);
set debug_sync = 'ib_panda_after_undo_mod signal s1 wait_for s2';
--send rollback;
 
connection con1;
set debug_sync='now wait_for s1';
# Just guarantee the redo logs in rollback is persistent by committing an irrelevant transaction.
insert into t1(id,c1,c2) values (9999, 9999, 9999);
 
--let $restart_parameters=restart:--debug=d,pause_rollback_on_recovery
--source include/kill_and_restart_mysqld.inc
--let $restart_parameters=
connection default;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connect(default,localhost,root,,test);
insert into t1 values (3, 100, 100, 1000); # c3 should be duplicate, but insert succeed.
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set global debug='-d,pause_rollback_on_recovery';
sleep 3;
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set global innodb_purge_run_now=ON;
 
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c3 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c3
--let $num_panda_c3_ignored = `SELECT $num_panda_c3_ignored+1`
--let $assert_count = $num_panda_c3_ignored
--source include/assert_grep.inc
 
--echo ######################### delete and rollback ####################################
--echo #
--echo # delete and rollback
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1(id,c1,c2) values (1, 1, 100);
insert into t1(id,c1,c2) values (2, null, null);
begin;
delete from t1 where c1 = 1;
delete from t1 where c1 is null;
select id,c1 from t1 force index(c1);
rollback;
select id,c1 from t1 force index(c1);

--echo #
--echo # delete and rollback (caused by failure of reporting undo)
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1(id,c1,c2) values (1, 1, 100);
insert into t1(id,c1,c2) values (2, null, null);
set debug="+d,ib_panda_index_report_undo_fail";
set global innodb_dbug_panda_index_id=0;
--error ER_UNDO_RECORD_TOO_BIG
delete from t1 where c1 = 1;
--eval set global innodb_dbug_panda_index_id=$c3_id
--error ER_UNDO_RECORD_TOO_BIG
delete from t1 where c1 = 1;
set global innodb_dbug_panda_index_id=0;
--error ER_UNDO_RECORD_TOO_BIG
delete from t1 where c1 is null;
--eval set global innodb_dbug_panda_index_id=$c3_id
--error ER_UNDO_RECORD_TOO_BIG
delete from t1 where c1 is null;

select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set debug="-d,ib_panda_index_report_undo_fail";

--echo #
--echo # delete and rollback. Kill mysqld after btree operations and before rollback done
--echo # After restart, the transaction will be rolled back again.
--echo # We should guarantee the Idempotence of rollback.
--echo # ib_panda_after_undo_mod
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1 values (1, 1, 100, 1000);
connection default;
begin;
delete from t1 where c1 = 1;
set debug_sync = 'ib_panda_after_undo_mod signal s1 wait_for s2';
--send rollback;
 
connection con1;
set debug_sync='now wait_for s1';
# Just guarantee the redo logs in rollback is persistent by committing an irrelevant transaction.
insert into t1(id,c1,c2) values (9999, 9999, 9999);
 
--let $restart_parameters=restart:--debug=d,pause_rollback_on_recovery
--source include/kill_and_restart_mysqld.inc
--let $restart_parameters=
connection default;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connect(default,localhost,root,,test);
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set global debug='-d,pause_rollback_on_recovery';
sleep 3;
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c3 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c3
--let $num_panda_c3_ignored = `SELECT $num_panda_c3_ignored+1`
--let $assert_count = $num_panda_c3_ignored
--source include/assert_grep.inc
 
 
--echo ######################### update by (delete+insert) and rollback ####################################
--echo #
--echo # update by delete + insert and rollback
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1(id,c1,c2) values(1,1,100);
begin;
update t1 set c1 = 2 where c1 = 1;
select id,c1 from t1 force index(c1);
rollback;
insert into t1(id,c1,c2) values (2,null,null);
begin;
update t1 set id=3 where id =2;
select id,c1 from t1 force index(c1);
rollback;
select id,c1 from t1 force index(c1);

--echo #
--echo # update by delete + insert, rollback caused by failure of reporting insert undo
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1(id,c1,c2) values(1,1,100);
begin;
SET DEBUG_SYNC='before_row_ins_sec_index_entry SIGNAL s1 WAIT_FOR s2';
SET DEBUG ="+d,ib_panda_index_report_undo_fail";
set global innodb_dbug_panda_index_id=999;
--send update t1 set c1 = 2 where c1 = 1;

connection con1;
SET DEBUG_SYNC='NOW WAIT_FOR s1';
--eval SET GLOBAL innodb_dbug_panda_index_id=$c1_id
SET DEBUG_SYNC='NOW SIGNAL s2';

connection default;
--error ER_UNDO_RECORD_TOO_BIG 
--reap
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set debug="-d,ib_panda_index_report_undo_fail";
set DEBUG_SYNC='RESET';

insert into t1(id,c1,c2) values (2,null,null);
begin;
SET DEBUG_SYNC='before_row_ins_sec_index_entry SIGNAL s1 WAIT_FOR s2';
SET DEBUG ="+d,ib_panda_index_report_undo_fail";
set global innodb_dbug_panda_index_id=999;
--send update t1 set id=3 where id =2;

connection con1;
SET DEBUG_SYNC='NOW WAIT_FOR s1';
--eval SET GLOBAL innodb_dbug_panda_index_id=$c1_id
SET DEBUG_SYNC='NOW SIGNAL s2';

connection default;
--error ER_UNDO_RECORD_TOO_BIG 
--reap
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set debug="-d,ib_panda_index_report_undo_fail";
set DEBUG_SYNC='RESET';

--echo #
--echo # update by (delete+insert) and rollback. Kill mysqld after btree operations and before rollback done
--echo # After restart, the transaction will be rolled back again.
--echo # We should guarantee the Idempotence of rollback.
--echo # ib_panda_after_undo_ins
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1(id,c1,c2) values(1,1,100);
connection default;
begin;
update t1 set c1 = 2 where c1 = 1;
set debug_sync = 'ib_panda_after_undo_ins signal s1 wait_for s2';
--send rollback;

connection con1;
set debug_sync='now wait_for s1';
# Just guarantee the redo logs in rollback is persistent by committing an irrelevant transaction.
insert into t1(id,c1,c2) values (9999, 9999, 9999);

--let $restart_parameters=restart:--debug=d,pause_rollback_on_recovery
--source include/kill_and_restart_mysqld.inc
--let $restart_parameters=
connection default;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connect(default,localhost,root,,test);

insert into t1(id,c1,c2) values (2,2,100); # c1 should be duplicate, but insert succeed.
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set global debug='-d,pause_rollback_on_recovery';
sleep 3;
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c1 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c1
--let $num_panda_c1_ignored = `SELECT $num_panda_c1_ignored+1`
--let $assert_count = $num_panda_c1_ignored
--source include/assert_grep.inc

--echo # ib_panda_after_undo_mod
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1(id,c1,c2) values(1,1,100);
connection default;
begin;
update t1 set c1 = 2 where c1 = 1;
set debug_sync = 'ib_panda_after_undo_mod signal s1 wait_for s2';
--send rollback;

connection con1;
set debug_sync='now wait_for s1';
# Just guarantee the redo logs in rollback is persistent by committing an irrelevant transaction.
insert into t1(id,c1,c2) values (9999, 9999, 9999);

--let $restart_parameters=restart:--debug=d,pause_rollback_on_recovery
--source include/kill_and_restart_mysqld.inc
--let $restart_parameters=
connection default;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connect(default,localhost,root,,test);

insert into t1(id,c1,c2) values (2,2,100); # c1 should be duplicate, but insert succeed.
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set global debug='-d,pause_rollback_on_recovery';
sleep 3;
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c1 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c1
--let $num_panda_c1_ignored = `SELECT $num_panda_c1_ignored+2`
--let $assert_count = $num_panda_c1_ignored
--source include/assert_grep.inc

--echo # ib_clust_after_undo_mod
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1(id,c1,c2) values(1,1,100);
connection default;
begin;
update t1 set c1 = 2 where c1 = 1;
set debug_sync = 'ib_clust_after_undo_mod signal s1 wait_for s2';
--send rollback;

connection con1;
set debug_sync='now wait_for s1';
# Just guarantee the redo logs in rollback is persistent by committing an irrelevant transaction.
insert into t1(id,c1,c2) values (9999, 9999, 9999);

--let $restart_parameters=restart:--debug=d,pause_rollback_on_recovery
--source include/kill_and_restart_mysqld.inc
--let $restart_parameters=
connection default;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connect(default,localhost,root,,test);

insert into t1(id,c1,c2) values (2,2,100); # c1 should be duplicate, but insert succeed.
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set global debug='-d,pause_rollback_on_recovery';
sleep 3;
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c1 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c1
--let $num_panda_c1_ignored = `SELECT $num_panda_c1_ignored+2`
--let $assert_count = $num_panda_c1_ignored
--source include/assert_grep.inc
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check cluster undo record has been ignored
--let $assert_select = Ignore clust undo record due to not find a record that matching roll_ptr, table_name=test/t1
--let $num_clustered_ignored = `SELECT $num_clustered_ignored+1`
--let $assert_count = $num_clustered_ignored 
--source include/assert_grep.inc


--echo ######################### update by modify and rollback ####################################
--echo #
--echo # update by modify and rollback
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1(id,c1,c2) values(1,1,100);
begin;
update t1 set id = id + 1;
select id,c1 from t1 force index(c1);
rollback;
select id,c1 from t1 force index(c1);

--echo #
--echo # update by modify and rollback (caused by failure of reporting undo)
delete from t1;
insert into t1(id,c1,c2) values(1,1,100);
begin;
SET DEBUG ="+d,ib_panda_index_report_undo_fail";
SET GLOBAL innodb_dbug_panda_index_id=0;
--error ER_UNDO_RECORD_TOO_BIG
update t1 set id = id + 1;
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
SET DEBUG ="-d,ib_panda_index_report_undo_fail";

--echo #
--echo # update by modify and rollback. Kill mysqld after btree operations and before rollback done
--echo # After restart, the transaction will be rolled back again.
--echo # We should guarantee the Idempotence of rollback.
--echo # ib_clust_after_undo_mod
delete from t1;
--source suite/innodb/include/force_purge.inc
insert into t1 values(1,1,100,1);
connection default;
begin;
update t1 set id = 2 where id=1;
set debug_sync = 'ib_clust_after_undo_mod signal s1 wait_for s2';
--send rollback;

connection con1;
set debug_sync='now wait_for s1';
# Just guarantee the redo logs in rollback is persistent by committing an irrelevant transaction.
insert into t1(id,c1,c2) values (9999, 9999, 9999);

--let $restart_parameters=restart:--debug=d,pause_rollback_on_recovery
--source include/kill_and_restart_mysqld.inc
--let $restart_parameters=
connection default;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connect(default,localhost,root,,test);

update t1 set id=3 where id=1; # As btree ops of rollback have been done, id=1 is re-inserted.
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
set global debug='-d,pause_rollback_on_recovery';
sleep 3;
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
select id,c3 from t1 force index(c3);
select * from t1 force index(primary);
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c1 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c1
--let $num_panda_c1_ignored = `SELECT $num_panda_c1_ignored+1`
--let $assert_count = $num_panda_c1_ignored
--source include/assert_grep.inc
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check c3 panda undo record has been ignored
--let $assert_select = Ignore panda undo record due to not find a record that matching roll_ptr, table_name=test/t1,index_name=c3
--let $num_panda_c3_ignored = `SELECT $num_panda_c3_ignored+1`
--let $assert_count = $num_panda_c3_ignored
--source include/assert_grep.inc

# cluster delete undo can find a record but roll_ptr can't match
# and cluster insert unto can't find an exact record.
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback
--let $assert_text= Check cluster undo record has been ignored
--let $assert_select = Ignore clust undo record due to not find a record that matching roll_ptr, table_name=test/t1
--let $num_clustered_ignored = `SELECT $num_clustered_ignored+1`
--let $assert_count = $num_clustered_ignored 
--source include/assert_grep.inc


#Cleanup
drop table t1;
--source suite/innodb/include/force_purge.inc

