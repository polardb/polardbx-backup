--echo #
--echo # This test evaluates the different locking behaviors of unique constraint checks
--echo # between standard unique keys and Panda unique keys.
--echo #

select @@innodb_page_size;
select @@innodb_default_row_format;
--source include/have_debug.inc
--source include/have_debug_sync.inc
--source include/skip_flashback_area.inc
--source ../../innodb/include/prepare_show_locks.inc

SET @old_innodb_stats_auto_recalc = @@innodb_stats_auto_recalc;
SET GLOBAL innodb_stats_auto_recalc = OFF;

SET GLOBAL innodb_purge_stop_now = ON;

SET @old_transaction_isolation = @@transaction_isolation;
SET GLOBAL transaction_isolation = 'READ-COMMITTED';

SET @old_innodb_lock_wait_timeout = @@innodb_lock_wait_timeout;
SET GLOBAL innodb_lock_wait_timeout = 100;

set global innodb_deadlock_detect=off;

SET @old_opt_index_format_panda_enabled = @@opt_index_format_panda_enabled;

--connect(con1,localhost,root,,)
  CALL register_connection("con1");
--connect(con2,localhost,root,,)
  CALL register_connection("con2");

--echo 
--echo # Case 1: Two threads attempt to insert the same value into a unique key concurrently
--echo # Panda UK:
CREATE TABLE t1 (
       a INT NOT NULL,
       b INT NOT NULL,
       PRIMARY KEY(b),
       UNIQUE KEY(a))
ENGINE=INNODB;

--connection con1
# Create and delete-mark an index record
INSERT INTO t1 VALUES (1,1),(2,2);
DELETE FROM t1;
SET debug_sync = 'row_ins_panda_entry_inserted SIGNAL con1_locks_done WAIT_FOR con1_go';
--send INSERT INTO t1 VALUES (1,2);

--connection con2
SET debug_sync = 'now WAIT_FOR con1_locks_done';
SET debug_sync = 'lock_wait_suspend_thread_enter SIGNAL con2_blocked WAIT_FOR con2_go';
--send INSERT INTO t1 VALUES (1,3);

--connection default
SET debug_sync = 'now WAIT_FOR con2_blocked';
CALL show_locks();
SET debug_sync = 'now SIGNAL con2_go';
SET debug_sync = 'now SIGNAL con1_go';

--connection con1
--reap

--connection con2
--error ER_DUP_ENTRY
--reap

--connection default
SELECT * FROM t1;
CHECK TABLE t1;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo
--echo # Standard UK: Deadlock
SET opt_index_format_panda_enabled=off;
SET GLOBAL opt_index_format_panda_enabled=off;
CREATE TABLE t2 (
       a INT NOT NULL,
       b INT NOT NULL,
       PRIMARY KEY(b),
       UNIQUE KEY(a))
ENGINE=INNODB;

--connection con1
# Create and delete-mark an index record
INSERT INTO t2 VALUES (1,1),(2,2);
DELETE FROM t2;
SET debug_sync = 'row_ins_ancient_sec_index_entry_dup_locks_created_success SIGNAL con1_locks_done WAIT_FOR con1_go';
--send INSERT INTO t2 VALUES (1,2);

--connection con2
SET debug_sync = 'now WAIT_FOR con1_locks_done';
SET debug_sync = 'row_ins_ancient_sec_index_entry_dup_locks_created_success SIGNAL con2_locks_done WAIT_FOR con2_go';
--send INSERT INTO t2 VALUES (1,3);

--connection default
SET debug_sync = 'now WAIT_FOR con2_locks_done';
SET debug_sync = 'now SIGNAL con2_go';
SET debug_sync = 'now SIGNAL con1_go';
# Deadlock
CALL show_locks();

set global innodb_deadlock_detect=on;

--connection con1
--reap

--connection con2
--error ER_LOCK_DEADLOCK
--reap

--connection default

SELECT * FROM t2;
CHECK TABLE t2;

set global innodb_deadlock_detect=off;
--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo 
--echo # Case 2: Insert non-duplicate value
--echo # Panda UK: Success
--connection con1
BEGIN;
INSERT INTO t1 VALUES (2,5);

--connection con2
BEGIN;
INSERT INTO t1 VALUES (3,7);

--connection default
CALL show_locks();

--connection con1
commit;

--connection con2
commit;

--connection default
SELECT * FROM t1;
CHECK TABLE t1;

--echo # Standard UK: Lock wait timeout
--connection con1
BEGIN;
INSERT INTO t2 VALUES (2,5);

--connection con2
BEGIN;
SET debug_sync = 'lock_wait_suspend_thread_enter SIGNAL con2_blocked WAIT_FOR con2_go';
--send INSERT INTO t2 VALUES (3,7);

--connection default
SET debug_sync = 'now WAIT_FOR con2_blocked';
CALL show_locks();
SET debug_sync = 'now SIGNAL con2_go';

--connection con2
--error ER_LOCK_WAIT_TIMEOUT
--reap

--connection con1
commit;

--connection default
SELECT * FROM t2;
CHECK TABLE t2;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo 
--echo # Case 3: Inheriting locks generated in conflict check (purge driven)
--echo # Panda UK:
--connection con1
DELETE FROM t1;
BEGIN;
INSERT INTO t1 VALUES (1,3);

--connection con2
BEGIN;
SET debug_sync = 'lock_wait_suspend_thread_enter SIGNAL con2_blocked WAIT_FOR con2_go';
--send INSERT INTO t1 VALUES (1,4);

--connection default
SET debug_sync = 'now WAIT_FOR con2_blocked';
CALL show_locks();
SET debug_sync = 'now SIGNAL con2_go';
SET GLOBAL innodb_purge_run_now = ON;
--source include/wait_innodb_all_purged.inc
CALL show_locks();

--connection con1
commit;

--connection con2
--error ER_DUP_ENTRY
--reap
commit;

--connection default
SELECT * FROM t1;
CHECK TABLE t1;

--echo # Standard UK: Deadlock
SET GLOBAL innodb_purge_stop_now = ON;
--connection con1
DELETE FROM t2;
BEGIN;
SET debug_sync = 'row_ins_ancient_sec_index_entry_dup_locks_created_success SIGNAL con1_locks_done WAIT_FOR con1_go';
--send INSERT INTO t2 VALUES (1,3);

--connection con2
BEGIN;
SET debug_sync = 'now WAIT_FOR con1_locks_done';
SET debug_sync = 'row_ins_ancient_sec_index_entry_dup_locks_created_success SIGNAL con2_locks_done WAIT_FOR con2_go';
--send INSERT INTO t2 VALUES (1,4);

--connection default
SET debug_sync = 'now WAIT_FOR con2_locks_done';
CALL show_locks();
SET GLOBAL innodb_purge_run_now = ON;
--source include/wait_innodb_all_purged.inc
CALL show_locks();

SET debug_sync = 'now SIGNAL con2_go';
--sleep 10
SET debug_sync = 'now SIGNAL con1_go';
sleep 3;
CALL show_locks();

set global innodb_deadlock_detect=on;

--connection con1
--error ER_LOCK_DEADLOCK
--reap
commit;

--connection con2
--reap
rollback;

--connection default
SELECT * FROM t2;
CHECK TABLE t2;

--echo 
--echo # Case 4: Inheriting locks generated in conflict check (rollback driven)
--echo # Panda UK:
SET opt_index_format_panda_enabled=on;
set global innodb_purge_run_now=1;
create table t3(
 f1 int auto_increment primary key,
 f2 int unique key,
 f3 int unique key
);
insert into t3 values (1, 10, 100);
insert into t3 values (2,20,200);
set global innodb_purge_stop_now=1;
delete from t3 where f1=1;

--connection con1
begin;
set debug_sync='before_row_undo_mod_panda_rec signal s1 wait_for s2';
--send insert into t3 values (1,10,200);

--connection default
set debug_sync='now wait_for s1';
CALL show_locks();
set global innodb_purge_run_now=1;
--source include/wait_innodb_all_purged.inc
CALL show_locks();
set debug_sync='now signal s2';

--connection con1
--error ER_DUP_ENTRY
--reap
CALL show_locks();
rollback;

--connection default
SELECT * FROM t3;
CHECK TABLE t3;

--disconnect con1
--disconnect con2

DROP TABLE t1;
DROP TABLE t2;
DROP TABLE t3;

SET GLOBAL innodb_stats_auto_recalc = @old_innodb_stats_auto_recalc;
SET GLOBAL transaction_isolation = @old_transaction_isolation;
SET GLOBAL innodb_lock_wait_timeout = @old_innodb_lock_wait_timeout;
SET GLOBAL innodb_purge_run_now = ON;
SET GLOBAL opt_index_format_panda_enabled=@old_opt_index_format_panda_enabled;

--source ../../innodb/include/cleanup_show_locks.inc
