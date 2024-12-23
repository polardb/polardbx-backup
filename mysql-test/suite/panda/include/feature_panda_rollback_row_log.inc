--source include/have_debug.inc

--echo ###########################################################
--echo ## The following cases are for online ddl + rollback.
--echo ############################################################
--echo

connect (con1,localhost,root,,);
connect (con2,localhost,root,,);

select @@innodb_page_size;
select @@innodb_default_row_format;
--echo ###########################################################
--echo # DDL Scenario 1: Panda index reports DELETE_MARK, and rollback.
--echo # 1.1 Both dml and rollback produce row_logs.
connection default;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
INSERT INTO t1 VALUES (2,2);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
DELETE FROM t1 WHERE id = 1;
ROLLBACK;
SET DEBUG_SYNC = 'now SIGNAL s2';

connection default;
--reap
select id,c1 from t1 force index(primary);
select id,c1 from t1 force index(uk1);
drop table t1;

--echo ###########################################################
--echo # 1.2 dml produce row_logs while rollback do actual btree ops directly.
connection default;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
INSERT INTO t1 VALUES (2,2);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
SET DEBUG_SYNC = 'row_log_apply_after  WAIT_FOR s3';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)


connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
DELETE FROM t1 WHERE id = 1;
SET DEBUG_SYNC = 'now SIGNAL s2';
ROLLBACK;
SET DEBUG_SYNC = 'now SIGNAL s3';

connection default;
--reap
select id,c1 from t1 force index(primary);
select id,c1 from t1 force index(uk1);
drop table t1;


--echo ###########################################################
--echo # 1.3: auto rollback by restarting mysqld.
connection con1;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
INSERT INTO t1 VALUES (2,2);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--error 2013
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con2;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
DELETE FROM t1 WHERE id = 1;

--source include/kill_and_restart_mysqld.inc
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback_row_log
--let $assert_file=$MYSQLTEST_VARDIR/log/mysqld.1.err
--let $assert_text= .*Table.*t1.* has no index_id = .*ignoring the index.*
--let $assert_select=Table.*t1.* has no index_id = .*ignoring the index
# This case produced 1 undo log.
--let $assert_count= 1
--source include/assert_grep.inc

connection con1;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect(default,localhost,root,,test);
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connection con1;
select id,c1 from t1 force index(primary);

drop table t1;

--echo ###########################################################
--echo # 1.4: inject failure in reporting rlog undo record.
--echo # DML trx won't rollback, DDL will fail instead.
connection default;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
INSERT INTO t1 VALUES (2,2);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
SET DEBUG ="+d,ib_panda_index_report_undo_fail";
SET GLOBAL innodb_dbug_panda_index_id=0;
DELETE FROM t1 WHERE id = 1;
COMMIT;
SET DEBUG_SYNC = 'now SIGNAL s2';
SET DEBUG ="-d,ib_panda_index_report_undo_fail";

connection default;
--error ER_UNDO_RECORD_TOO_BIG
--reap
select id,c1 from t1 force index(primary);
SET DEBUG_SYNC = 'RESET';
drop table t1;


--echo ###########################################################
--echo # DDL Scenario 2: Panda index reports UPD_EXIST_REC, and rollback.
--echo # But in the online ddl process, the undo driven by panda row_log is not UPD_EXIST_REC but DEL_MARK+INSERT.
--echo # 2.1 Both dml and rollback produce row_logs.
connection default;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
UPDATE t1 SET id=2 WHERE id=1;
ROLLBACK;
SET DEBUG_SYNC = 'now SIGNAL s2';

connection default;
--reap
select id,c1 from t1 force index(primary);
select id,c1 from t1 force index(uk1);
drop table t1;


--echo ###########################################################
--echo # 2.2 dml produce row_logs while rollback do actual btree ops directly.
connection default;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
SET DEBUG_SYNC = 'row_log_apply_after  WAIT_FOR s3';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)


connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
UPDATE t1 SET id=2 WHERE id=1;
SET DEBUG_SYNC = 'now SIGNAL s2';
ROLLBACK;
SET DEBUG_SYNC = 'now SIGNAL s3';

connection default;
--reap
select id,c1 from t1 force index(primary);
select id,c1 from t1 force index(uk1);
drop table t1;


--echo ###########################################################
--echo # 2.3: auto rollback by restarting mysqld.
connection con1;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--error 2013
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con2;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
UPDATE t1 SET id=2 WHERE id=1;

--source include/kill_and_restart_mysqld.inc
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback_row_log
--let $assert_file=$MYSQLTEST_VARDIR/log/mysqld.1.err
--let $assert_text= .*Table.*t1.* has no index_id = .*ignoring the index.*
--let $assert_select=Table.*t1.* has no index_id = .*ignoring the index
# This case produced 2 undo logs
--let $assert_count= 3
--source include/assert_grep.inc

connection con1;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect(default,localhost,root,,test);
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connection con1;
select id,c1 from t1 force index(primary);

drop table t1;

--echo ###########################################################
--echo # 2.4 inject failure in reporting rlog undo record.
--echo # DML trx won't rollback, DDL will fail instead.
connection default;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
SET DEBUG ="+d,ib_panda_index_report_undo_fail";
SET GLOBAL innodb_dbug_panda_index_id=999;
SET DEBUG_SYNC='row_upd_panda_only_pk_before_write_ins_row_log SIGNAL s1 WAIT_FOR s2';
--send UPDATE t1 SET id=2 WHERE id=1;

connection con2;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
SET GLOBAL innodb_dbug_panda_index_id=0;
SET DEBUG_SYNC = 'now SIGNAL s2';

connection con1;
--reap
commit;
SET DEBUG_SYNC = 'now SIGNAL s2';
SET DEBUG ="-d,ib_panda_index_report_undo_fail";
SET DEBUG_SYNC = 'RESET';

connection default;
--error ER_UNDO_RECORD_TOO_BIG
--reap
select id,c1 from t1 force index(primary);
drop table t1;


--echo ###########################################################
--echo # DDL Scenario 3: Panda index reports UPD_DEL_REC undo, and rollback.
--echo # But in the online ddl process, the undo driven by panda row_log is not UPD_DEL_REC but INSERT_REC.
--echo # 3.1 Both dml and rollback produce row_logs.
connection default;
set global innodb_purge_stop_now=ON;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
INSERT INTO t1 VALUES (2,2);
DELETE FROM t1 where id=1;
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
INSERT INTO t1 VALUES (3,1);
ROLLBACK;
SET DEBUG_SYNC = 'now SIGNAL s2';

connection default;
--reap
select id,c1 from t1 force index(primary);
select id,c1 from t1 force index(uk1);
drop table t1;
set global innodb_purge_run_now=ON;

--echo ###########################################################
--echo # 3.2 dml produce row_logs while rollback do actual btree ops directly.
connection default;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
INSERT INTO t1 VALUES (2,2);
DELETE FROM t1 where id=1;
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
SET DEBUG_SYNC = 'row_log_apply_after  WAIT_FOR s3';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)


connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
INSERT INTO t1 VALUES (3,1);
SET DEBUG_SYNC = 'now SIGNAL s2';
ROLLBACK;
SET DEBUG_SYNC = 'now SIGNAL s3';

connection default;
--reap
select id,c1 from t1 force index(primary);
select id,c1 from t1 force index(uk1);
drop table t1;


--echo ###########################################################
--echo # 3.3: auto rollback by restarting mysqld.
connection con1;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
INSERT INTO t1 VALUES (2,2);
DELETE FROM t1 where id=1;
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--error 2013
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con2;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
INSERT INTO t1 VALUES (3,1);

--source include/kill_and_restart_mysqld.inc
--let $assert_only_after = CURRENT_TEST: lizard.feature_panda_rollback_row_log
--let $assert_file=$MYSQLTEST_VARDIR/log/mysqld.1.err
--let $assert_text= .*Table.*t1.* has no index_id = .*ignoring the index.*
--let $assert_select=Table.*t1.* has no index_id = .*ignoring the index
# This case produced 1 undo log.
--let $assert_count= 4
--source include/assert_grep.inc

connection con1;
--error 2013
--reap
disconnect default;
disconnect con1;
disconnect con2;
connect(default,localhost,root,,test);
connect (con1,localhost,root,,);
connect (con2,localhost,root,,);
connection con1;
select id,c1 from t1 force index(primary);

drop table t1;

--echo ###########################################################
--echo # 3.4: inject failure in reporting rlog undo record.
--echo # DML trx won't rollback, DDL will fail instead.
connection default;
set global innodb_purge_stop_now=ON;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
INSERT INTO t1 VALUES (2,2);
DELETE FROM t1 where id=1;
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
SET DEBUG ="+d,ib_panda_index_report_undo_fail";
SET GLOBAL innodb_dbug_panda_index_id=0;
INSERT INTO t1 VALUES (3,1);
COMMIT;
SET DEBUG_SYNC = 'now SIGNAL s2';
SET DEBUG ="-d,ib_panda_index_report_undo_fail";

connection default;
--error ER_UNDO_RECORD_TOO_BIG
--reap
select id,c1 from t1 force index(primary);
SET DEBUG_SYNC = 'RESET';
drop table t1;
set global innodb_purge_run_now=ON;


--echo ###########################################################
--echo # DDL Scenario 4: Rollback delete-mark records after row_log_apply done and before index->is_committed() == true.
--echo # But after row_log_apply done and before rollback, insert a duplicate row.
--echo # insert and rollback should be success, while ddl is aborted.
connection default;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int);
INSERT INTO t1 VALUES (1,1);
INSERT INTO t1 VALUES (2,2);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
SET DEBUG_SYNC = 'row_log_apply_after  WAIT_FOR s3';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1)

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
DELETE FROM t1 where id=1;
SET DEBUG_SYNC = 'now SIGNAL s2';

connection con2;
insert into t1 values (3,1);

connection con1;
ROLLBACK;
SET DEBUG_SYNC = 'now SIGNAL s3';

connection default;
--error ER_DUP_UNKNOWN_IN_INDEX
--reap
select id,c1 from t1 force index(primary);
drop table t1;

--echo ###########################################################
--echo # DDL Scenario 5: Similar with DDL Scenario 4, but insert a duplicate row with null value( so not duplicate).
connection default;
SET opt_index_format_panda_enabled=on;
CREATE TABLE t1 (id int primary key, c1 int,c2 int);
INSERT INTO t1 VALUES (1,1,null);
INSERT INTO t1 VALUES (2,2,null);
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
SET DEBUG_SYNC = 'row_log_apply_after  WAIT_FOR s3';
--send ALTER TABLE t1 ADD UNIQUE KEY uk1(c1,c2)

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
BEGIN;
DELETE FROM t1 where id=1;
SET DEBUG_SYNC = 'now SIGNAL s2';

connection con2;
insert into t1 values (3,1,null);

connection con1;
ROLLBACK;
SET DEBUG_SYNC = 'now SIGNAL s3';

connection default;
--reap
select id,c1 from t1 force index(primary);
drop table t1;


