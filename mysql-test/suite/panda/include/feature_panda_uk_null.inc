--echo #
--echo # This test verifies that NULL values are properly handled in Panda unique keys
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

SET GLOBAL opt_index_format_panda_enabled=on;

--connect(con1,localhost,root,,)
  CALL register_connection("con1");
--connect(con2,localhost,root,,)
  CALL register_connection("con2");

--echo
--echo # Case 1: Verify that multiple NULL values are allowed in a panda unique key
CREATE TABLE t1 (
  id INT PRIMARY KEY,
  uk_col INT,
  data VARCHAR(50),
  UNIQUE KEY (uk_col)
) ENGINE=InnoDB;

--connection default
INSERT INTO t1 VALUES (1, NULL, 'First NULL');
INSERT INTO t1 VALUES (2, NULL, 'Second NULL');
INSERT INTO t1 VALUES (3, NULL, 'Third NULL');
INSERT INTO t1 VALUES (4, 10, 'Non-NULL value');

SELECT * FROM t1 ORDER BY id;
CHECK TABLE t1;

--echo
--echo # Case 2: Verify unique constraint is enforced for non-NULL values
--connection default
--error ER_DUP_ENTRY
INSERT INTO t1 VALUES (5, 10, 'Duplicate non-NULL');

--echo
--echo # Case 3: Test concurrent operations with NULL values
--connection con1
BEGIN;
INSERT INTO t1 VALUES (5, NULL, 'Fourth NULL from con1');

--connection con2
BEGIN;
INSERT INTO t1 VALUES (6, NULL, 'Fifth NULL from con2');
COMMIT;

--connection con1
COMMIT;

--connection default
SELECT * FROM t1 ORDER BY id;
CHECK TABLE t1;

--echo
--echo # Case 4: Test transaction isolation with NULL values
--connection con1
BEGIN;
UPDATE t1 SET uk_col = 20 WHERE id = 1;

--connection con2
BEGIN;
--echo # This should not block even though con1 is updating uk_col
UPDATE t1 SET uk_col = NULL WHERE id = 4;
COMMIT;

--connection con1
COMMIT;

--connection default
SELECT * FROM t1 ORDER BY id;
CHECK TABLE t1;

--echo
--echo # Case 5: Test locking behavior with NULL values
--connection con1
BEGIN;
INSERT INTO t1 VALUES (7, 30, 'New non-NULL value');

--connection con2
BEGIN;
SET debug_sync = 'lock_wait_suspend_thread_enter SIGNAL con2_blocked WAIT_FOR con2_go';
--send INSERT INTO t1 VALUES (8, 30, 'Conflicting non-NULL value');

--connection default
SET debug_sync = 'now WAIT_FOR con2_blocked';
CALL show_locks();

--connection con1
COMMIT;

SET debug_sync = 'now SIGNAL con2_go';

--connection con2
--error ER_DUP_ENTRY
--reap
ROLLBACK;

--connection default
--echo # Now test with NULL values - should not conflict
--connection con1
BEGIN;
INSERT INTO t1 VALUES (8, NULL, 'Another NULL con1');

--connection con2
BEGIN;
INSERT INTO t1 VALUES (9, NULL, 'Another NULL con2');
COMMIT;

--connection con1
COMMIT;

--connection default
SELECT * FROM t1 ORDER BY id;
CHECK TABLE t1;

--echo
--echo # Case 6: Test UPDATE operations changing NULL to non-NULL and vice versa
--connection con1
BEGIN;
UPDATE t1 SET uk_col = 40 WHERE id = 2;

--connection con2
BEGIN;
UPDATE t1 SET uk_col = 50 WHERE id = 3;
COMMIT;

--connection con1
COMMIT;

--connection default
SELECT * FROM t1 ORDER BY id;

--connection con1
BEGIN;
UPDATE t1 SET uk_col = NULL WHERE id = 7;

--connection con2
BEGIN;
SET debug_sync = 'lock_wait_suspend_thread_enter SIGNAL con2_blocked WAIT_FOR con2_go';
--send UPDATE t1 SET uk_col = 40 WHERE id = 8;

--connection default
CALL show_locks();

--connection con2
--error ER_DUP_ENTRY
--reap
ROLLBACK;

--connection con1
COMMIT;

--connection default
SELECT * FROM t1 ORDER BY id;
CHECK TABLE t1;

--echo
--echo # Case 7: Test delete and purge behavior with NULL values
--connection default
DELETE FROM t1 WHERE uk_col IS NULL;
SET GLOBAL innodb_purge_run_now = ON;
--source include/wait_innodb_all_purged.inc

--connection con1
INSERT INTO t1 VALUES (10, NULL, 'New NULL after purge');
INSERT INTO t1 VALUES (11, NULL, 'Another NULL after purge');
SELECT * FROM t1 ORDER BY id;
CHECK TABLE t1;

--echo
--echo # Case 8: Test ordering of NULL vs non-NULL values in panda unique index
--connection default
DROP TABLE IF EXISTS t1;

CREATE TABLE t1 (
  id INT PRIMARY KEY,
  uk_col INT,
  data VARCHAR(50),
  UNIQUE KEY (uk_col)
) ENGINE=InnoDB;

INSERT INTO t1 VALUES (1, NULL, 'NULL value 1');
INSERT INTO t1 VALUES (2, NULL, 'NULL value 2');
INSERT INTO t1 VALUES (3, 10, 'Value 10');
INSERT INTO t1 VALUES (4, 5, 'Value 5');
INSERT INTO t1 VALUES (5, 15, 'Value 15');
INSERT INTO t1 VALUES (6, NULL, 'NULL value 3');

--echo # Test ordering in full index scan (NULLs should come first)
SELECT id, uk_col, data FROM t1 FORCE INDEX(uk_col) ORDER BY uk_col;

--echo # Verify PRIMARY KEY ordering for NULL values with same uk_col
SELECT id, uk_col, data FROM t1 FORCE INDEX(uk_col) WHERE uk_col IS NULL ORDER BY uk_col, id;

--echo
--echo # Case 9: Test boundary conditions and range scans
--echo # Test range scan where lower bound is NULL
EXPLAIN SELECT id, uk_col FROM t1 FORCE INDEX(uk_col) WHERE uk_col >= 5 ORDER BY uk_col;
SELECT id, uk_col FROM t1 FORCE INDEX(uk_col) WHERE uk_col >= 5 ORDER BY uk_col;

--echo # Test range scan where results include NULLs
EXPLAIN SELECT id, uk_col FROM t1 FORCE INDEX(uk_col) WHERE uk_col IS NULL OR uk_col > 10 ORDER BY uk_col;
SELECT id, uk_col FROM t1 FORCE INDEX(uk_col) WHERE uk_col IS NULL OR uk_col > 10 ORDER BY uk_col;

--echo
--echo # Case 10: Test index-only scan behavior with NULL values
EXPLAIN SELECT uk_col FROM t1 FORCE INDEX(uk_col) ORDER BY uk_col;
SELECT uk_col FROM t1 FORCE INDEX(uk_col) ORDER BY uk_col;

--echo
--echo # Case 11: Test prefix matching behavior with NULLs
DROP TABLE IF EXISTS t2;
CREATE TABLE t2 (
  id INT PRIMARY KEY,
  uk_col VARCHAR(10),
  data VARCHAR(50),
  UNIQUE KEY (uk_col(5))
) ENGINE=InnoDB;

INSERT INTO t2 VALUES (1, NULL, 'NULL value 1');
INSERT INTO t2 VALUES (2, 'apple', 'Fruit 1');
INSERT INTO t2 VALUES (3, 'banana', 'Fruit 2');
INSERT INTO t2 VALUES (4, NULL, 'NULL value 2');
INSERT INTO t2 VALUES (5, 'apricot', 'Fruit 3');
INSERT INTO t2 VALUES (6, NULL, 'NULL value 3');

--echo # NULLs should be ordered first, followed by values in lexical order
SELECT id, uk_col, data FROM t2 FORCE INDEX(uk_col) ORDER BY uk_col;

--echo # Check ordering when both NULL and non-NULL values exist with the same prefix
SELECT id, uk_col, data FROM t2 FORCE INDEX(uk_col) WHERE uk_col IS NULL OR uk_col LIKE 'ap%' ORDER BY uk_col;

--echo
--echo # Case 12: Test behavior with multiple unique keys and mixed NULL/non-NULL values
--connection default
DROP TABLE IF EXISTS t3;

CREATE TABLE t3 (
  id INT PRIMARY KEY,
  uk_col1 INT,
  uk_col2 VARCHAR(20),
  uk_col3 INT,
  data VARCHAR(50),
  UNIQUE KEY uk1(uk_col1),
  UNIQUE KEY uk2(uk_col2 desc),
  UNIQUE KEY uk3(uk_col3)
) ENGINE=InnoDB;

--echo # Insert various combinations of NULL and non-NULL values across UKs
INSERT INTO t3 VALUES (1, 10, 'abc', 100, 'All non-NULL values');
INSERT INTO t3 VALUES (2, NULL, 'def', 200, 'First UK NULL');
INSERT INTO t3 VALUES (3, 20, NULL, 300, 'Second UK NULL');
INSERT INTO t3 VALUES (4, 30, 'ghi', NULL, 'Third UK NULL');
INSERT INTO t3 VALUES (5, NULL, NULL, 400, 'First and Second UK NULL');
INSERT INTO t3 VALUES (6, NULL, 'jkl', NULL, 'First and Third UK NULL');
INSERT INTO t3 VALUES (7, 40, NULL, NULL, 'Second and Third UK NULL');
INSERT INTO t3 VALUES (8, NULL, NULL, NULL, 'All UK NULL');
INSERT INTO t3 VALUES (9, 50, 'mno', 500, 'All non-NULL values 2');
INSERT INTO t3 VALUES (10, NULL, NULL, NULL, 'All UK NULL 2');

--echo # Test ordering via first UK
SELECT id, uk_col1, uk_col2, uk_col3 FROM t3 FORCE INDEX(uk1) ORDER BY uk_col1;

--echo # Test ordering via second UK
SELECT id, uk_col1, uk_col2, uk_col3 FROM t3 FORCE INDEX(uk2) ORDER BY uk_col2;

--echo # Test ordering via third UK
SELECT id, uk_col1, uk_col2, uk_col3 FROM t3 FORCE INDEX(uk3) ORDER BY uk_col3;

--echo # Test traversal order when first UK is NULL
SELECT id, uk_col1, uk_col2, uk_col3 FROM t3 FORCE INDEX(uk1) WHERE uk_col1 IS NULL ORDER BY uk_col1, id;

--echo # Test multi-column ordering with mixed NULLs
SELECT id, uk_col1, uk_col2, uk_col3 FROM t3 ORDER BY uk_col1, uk_col2, uk_col3;

--echo # Test composite UKs with mixed NULL values
DROP TABLE IF EXISTS t4;
CREATE TABLE t4 (
  id INT PRIMARY KEY,
  a INT,
  b INT,
  c INT,
  data VARCHAR(50),
  UNIQUE KEY uk_ab(a,b),
  UNIQUE KEY uk_bc(b,c desc)
) ENGINE=InnoDB;

--echo # Insert with different NULL patterns in composite keys
INSERT INTO t4 VALUES (1, 10, 20, 30, 'All columns non-NULL');
INSERT INTO t4 VALUES (2, NULL, 25, 35, 'First column NULL');
INSERT INTO t4 VALUES (3, 15, NULL, 40, 'Middle column NULL');
INSERT INTO t4 VALUES (4, 20, 30, NULL, 'Last column NULL');
INSERT INTO t4 VALUES (5, NULL, NULL, 45, 'First two columns NULL');
INSERT INTO t4 VALUES (6, 25, NULL, NULL, 'Last two columns NULL');
INSERT INTO t4 VALUES (7, NULL, 35, NULL, 'First and last columns NULL');
INSERT INTO t4 VALUES (8, NULL, NULL, NULL, 'All columns NULL');

--echo # Query using first composite index (a,b)
SELECT id, a, b, c FROM t4 FORCE INDEX(uk_ab) ORDER BY a, b;

--echo # Query using second composite index (b,c)
SELECT id, a, b, c FROM t4 FORCE INDEX(uk_bc) ORDER BY b, c;

--echo # Test partial key lookup with NULLs
SELECT id, a, b, c FROM t4 FORCE INDEX(uk_ab) WHERE a = 10;
SELECT id, a, b, c FROM t4 FORCE INDEX(uk_ab) WHERE a IS NULL;
SELECT id, a, b, c FROM t4 FORCE INDEX(uk_bc) WHERE b = 25;
SELECT id, a, b, c FROM t4 FORCE INDEX(uk_bc) WHERE b IS NULL;

--echo # Test partial key range scan
SELECT id, a, b, c FROM t4 FORCE INDEX(uk_ab) WHERE a IS NULL OR a > 15 ORDER BY a, b;
SELECT id, a, b, c FROM t4 FORCE INDEX(uk_bc) WHERE b IS NULL OR b > 25 ORDER BY b, c;


--echo # Clean up
--disconnect con1
--disconnect con2

--connection default
DROP TABLE t1;
DROP TABLE t2;
DROP TABLE t3;
DROP TABLE t4;

SET GLOBAL innodb_stats_auto_recalc = @old_innodb_stats_auto_recalc;
SET GLOBAL transaction_isolation = @old_transaction_isolation;
SET GLOBAL innodb_purge_run_now = ON;

--source ../../innodb/include/cleanup_show_locks.inc
