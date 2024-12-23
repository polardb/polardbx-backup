--echo #
--echo # This test evaluates the different locking behaviors, particularly replace and iodku, 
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
SET GLOBAL innodb_lock_wait_timeout = 5;

set global innodb_deadlock_detect=off;

SET @old_opt_index_format_panda_enabled = @@opt_index_format_panda_enabled;

--connect(con1,localhost,root,,)
  CALL register_connection("con1");
--connect(con2,localhost,root,,)
  CALL register_connection("con2");


--echo #
--echo # Test 1: UK Lock Wait with REPLACE
--echo # - Session1 REPLACE on existing UK1=100
--echo # - Session2 REPLACE on same UK1=100 (blocked)
--echo #
--echo # Panda UK:
CREATE TABLE t1 (
  id INT AUTO_INCREMENT PRIMARY KEY,
  uk1 INT UNIQUE,
  uk2 INT UNIQUE,
  c INT
) ENGINE=InnoDB;

INSERT INTO t1 (uk1, uk2, c) VALUES
  (100, 1000, 1),
  (200, 2000, 2);

--connection con1
BEGIN;
--send REPLACE INTO t1 (uk1, uk2, c) VALUES (100, 1001, 3)

--connection con2
sleep 1;
BEGIN;
--send REPLACE INTO t1 (uk1, uk2, c) VALUES (100, 1002, 4)

--connection default
sleep 1;
CALL show_locks();

--connection con2
--error ER_LOCK_WAIT_TIMEOUT
--reap
COMMIT;

--connection con1
--reap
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
CREATE TABLE t2 (
  id INT AUTO_INCREMENT PRIMARY KEY,
  uk1 INT UNIQUE,
  uk2 INT UNIQUE,
  c INT
) ENGINE=InnoDB;

INSERT INTO t2 (uk1, uk2, c) VALUES
  (100, 1000, 1),
  (200, 2000, 2);

--connection con1
BEGIN;
--send REPLACE INTO t2 (uk1, uk2, c) VALUES (100, 1001, 3)

--connection con2
sleep 1;
BEGIN;
--send REPLACE INTO t2 (uk1, uk2, c) VALUES (100, 1002, 4)

--connection default
sleep 1;
CALL show_locks();

--connection con2
--error ER_LOCK_WAIT_TIMEOUT
--reap
COMMIT;

--connection con1
--reap
COMMIT;

--connection default
SELECT * FROM t2;
CHECK TABLE t2;

--disable_warnings
SET DEBUG_SYNC= 'RESET';
--enable_warnings

--echo #
--echo # Test 2: IODKU UK Conflict Lock Wait
--echo # - Session1 UPDATE on same UK2=2000
--echo # - Session2 IODKU on existing UK2=2000 (blocked)
--echo #
--echo #
--echo # Panda UK:

--connection con1
BEGIN;
--send UPDATE t1 SET c = 20 WHERE uk2 = 2000

--connection con2
sleep 1;
SET innodb_lock_wait_timeout = 100;
BEGIN;
--send INSERT INTO t1 (uk1, uk2, c) VALUES (300, 2000, 9) ON DUPLICATE KEY UPDATE c = 10

--connection default
sleep 1;
CALL show_locks();

--connection con1
--reap
COMMIT;

--connection con2
--reap
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t1;
CHECK TABLE t1;

--echo #
--echo # Standard UK:
--connection con1
BEGIN;
--send UPDATE t2 SET c = 20 WHERE uk2 = 2000

--connection con2
sleep 1;
SET innodb_lock_wait_timeout = 100;
BEGIN;
--send INSERT INTO t2 (uk1, uk2, c) VALUES (300, 2000, 9) ON DUPLICATE KEY UPDATE c = 10

--connection default
sleep 1;
CALL show_locks();

--connection con1
--reap
COMMIT;

--connection con2
--reap
CALL show_locks();
COMMIT;

--connection default
SELECT * FROM t2;
CHECK TABLE t2;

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
