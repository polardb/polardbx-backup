--echo #
--echo # This test evaluates the different locking behaviors, particularly lock waiting, 
--echo # when comparing standard unique keys with Panda unique keys.
--echo #

--source include/have_debug.inc
--source include/have_debug_sync.inc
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
--echo # Case 1: Update: delete + insert (conflict on insert)
--echo # Panda UK:
CREATE TABLE t1 (
       a INT NOT NULL,
       b INT NOT NULL,
       PRIMARY KEY(b),
       UNIQUE KEY(a))
ENGINE=INNODB;

INSERT INTO t1 VALUES (1,1),(2,2),(3,3),(4,4),(5,5);

--connection con1
BEGIN;
DELETE FROM t1 WHERE a=3;
CALL show_locks();

--connection con2
BEGIN;
--send UPDATE t1 SET a=3 WHERE b=2;

--connection default
CALL show_locks();

--connection con1
COMMIT;

--connection con2
--reap
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t1;
CHECK TABLE t1;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo
--echo # Standard UK:
SET opt_index_format_panda_enabled=off;
SET GLOBAL opt_index_format_panda_enabled=off;
CREATE TABLE t2 (
       a INT NOT NULL,
       b INT NOT NULL,
       PRIMARY KEY(b),
       UNIQUE KEY(a))
ENGINE=INNODB;

INSERT INTO t2 VALUES (1,1),(2,2),(3,3),(4,4),(5,5);

--connection con1
BEGIN;
DELETE FROM t2 WHERE a=3;
CALL show_locks();

--connection con2
BEGIN;
--send UPDATE t2 SET a=3 WHERE b=2;

--connection default
CALL show_locks();

--connection con1
COMMIT;

--connection con2
--reap
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t2;
CHECK TABLE t2;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo 
--echo # Case 2: Update: update in-place (conflict on where condition) 
--echo # Panda UK:
--connection con1
BEGIN;
DELETE FROM t1 WHERE a=1;
CALL show_locks();

--connection con2
BEGIN;
--send UPDATE t1 SET b=10 WHERE a=1;

--connection default
CALL show_locks();

--connection con1
COMMIT;

--connection con2
--reap
SELECT * FROM t1;
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t1;
CHECK TABLE t1;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo
--echo # Standard UK:
--connection con1
BEGIN;
DELETE FROM t2 WHERE a=1;
CALL show_locks();

--connection con2
BEGIN;
--send UPDATE t2 SET b=10 WHERE a=1;

--connection default
CALL show_locks();

--connection con1
COMMIT;

--connection con2
--reap
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t2;
CHECK TABLE t2;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo 
--echo # Case 3: Insert: insert by modify 
--echo # Panda UK: 
--connection con1
BEGIN;
DELETE FROM t1 WHERE a=4;
CALL show_locks();

--connection con2
BEGIN;
--send INSERT INTO t1 VALUES(4,10);

--connection default
CALL show_locks();

--connection con1
COMMIT;

--connection con2
--reap
SELECT * FROM t1;
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t1;
CHECK TABLE t1;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo # Standard UK: 
--connection con1
BEGIN;
DELETE FROM t2 WHERE a=4;
CALL show_locks();

--connection con2
BEGIN;
--send INSERT INTO t2 VALUES(4,10);

--connection default
CALL show_locks();

--connection con1
COMMIT;

--connection con2
--reap
SELECT * FROM t2;
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t2;
CHECK TABLE t1;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo 
--echo # Case 4: Insert
--echo # Panda UK: 
--connection con1
SET TRANSACTION_ISOLATION = 'REPEATABLE-READ';
BEGIN;
SELECT * FROM t1 WHERE a >= 5 FOR SHARE;
CALL show_locks();

--connection con2
BEGIN;
--send INSERT INTO t1 VALUES(8,8);

--connection default
CALL show_locks();

--connection con1
COMMIT;

--connection con2
--reap
SELECT * FROM t1;
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t1;
CHECK TABLE t1;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo # Standard UK: 
--connection con1
SET TRANSACTION_ISOLATION = 'REPEATABLE-READ';
BEGIN;
SELECT * FROM t2 WHERE a >= 5 FOR SHARE;
CALL show_locks();

--connection con2
BEGIN;
--send INSERT INTO t2 VALUES(8,8);

--connection default
CALL show_locks();

--connection con1
COMMIT;

--connection con2
--reap
SELECT * FROM t2;
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t2;
CHECK TABLE t1;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo 
--echo # Case 5: Select for update/share
--echo # Panda UK:
--connection con1
SET TRANSACTION_ISOLATION = 'REPEATABLE-READ';
BEGIN;
SELECT * FROM t1 WHERE a >= 4 FOR SHARE;
CALL show_locks();

--connection con2
SET TRANSACTION_ISOLATION = 'READ-COMMITTED';
BEGIN;
SELECT * FROM t1 WHERE a <= 4 FOR SHARE;
CALL show_locks();

--connection con1
COMMIT;
BEGIN;
--send SELECT * FROM t1 WHERE a >= 4 FOR UPDATE;

--connection default
CALL show_locks();

--connection con2
COMMIT;
BEGIN;
--send SELECT * FROM t1 WHERE a <= 4 FOR UPDATE;

--connection con1
--reap
CALL show_locks();
COMMIT;

--connection con2
--reap
CALL show_locks();
COMMIT;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo # Standard UK:
--connection con1
SET TRANSACTION_ISOLATION = 'REPEATABLE-READ';
BEGIN;
SELECT * FROM t2 WHERE a >= 4 FOR SHARE;
CALL show_locks();

--connection con2
SET TRANSACTION_ISOLATION = 'READ-COMMITTED';
BEGIN;
SELECT * FROM t2 WHERE a <= 4 FOR SHARE;
CALL show_locks();

--connection con1
COMMIT;
BEGIN;
--send SELECT * FROM t2 WHERE a >= 4 FOR UPDATE;

--connection default
CALL show_locks();

--connection con2
COMMIT;
BEGIN;
--send SELECT * FROM t2 WHERE a <= 4 FOR UPDATE;

--connection con1
--reap
CALL show_locks();
COMMIT;

--connection con2
--reap
CALL show_locks();
COMMIT;

--connection default
--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--disconnect con1
--disconnect con2

DROP TABLE t1;
DROP TABLE t2;

SET GLOBAL innodb_stats_auto_recalc = @old_innodb_stats_auto_recalc;
SET GLOBAL transaction_isolation = @old_transaction_isolation;
SET GLOBAL innodb_lock_wait_timeout = @old_innodb_lock_wait_timeout;
SET GLOBAL innodb_purge_run_now = ON;
SET GLOBAL opt_index_format_panda_enabled=@old_opt_index_format_panda_enabled;
set global innodb_deadlock_detect=default;

--source ../../innodb/include/cleanup_show_locks.inc
