--echo #
--echo # This test verifies that purging works correctly with Panda unique keys
--echo # Testing both with and without flashback area option
--echo #

select @@innodb_page_size;
select @@innodb_default_row_format;
--source include/have_debug.inc
--source include/have_debug_sync.inc
--source include/load_sysvars.inc
--source ../../innodb/include/prepare_show_locks.inc

SET @old_innodb_stats_auto_recalc = @@innodb_stats_auto_recalc;
SET GLOBAL innodb_stats_auto_recalc = OFF;

SET @old_transaction_isolation = @@transaction_isolation;
SET GLOBAL transaction_isolation = 'REPEATABLE-READ';
SET @old_opt_index_format_panda_enabled = @@opt_index_format_panda_enabled;

SET GLOBAL opt_index_format_panda_enabled=on;
SET GLOBAL innodb_purge_stop_now = ON;
SET GLOBAL innodb_undo_retention = 0;
set global innodb_txn_retention = 600;

--connect(con1,localhost,root,,)
  CALL register_connection("con1"); 

--echo
--echo # PART 1: Test purging with standard tables (no flashback area)
--echo

--connection default

CREATE TABLE t1 (
  id INT PRIMARY KEY,
  uk_col INT,
  data VARCHAR(50),
  UNIQUE KEY (uk_col)
) ENGINE=InnoDB;

--echo # Insert data with NULL and non-NULL values in the unique key
INSERT INTO t1 VALUES (1, 10, 'Data 1');
INSERT INTO t1 VALUES (2, 20, 'Data 2');
INSERT INTO t1 VALUES (3, NULL, 'NULL data 1');
INSERT INTO t1 VALUES (4, NULL, 'NULL data 2');
INSERT INTO t1 VALUES (5, 30, 'Data 3');

--echo # Create versions for purging by updating records
BEGIN;
UPDATE t1 SET id = 11 WHERE uk_col = 10;
UPDATE t1 SET id = 15 WHERE uk_col = 30;
UPDATE t1 SET uk_col = 25 WHERE id = 2;
COMMIT;

--echo # Delete some records to create delete-marked records
BEGIN;
DELETE FROM t1 WHERE id IN (2, 4);
COMMIT;

--echo # Current data after updates and deletes
--connection con1
begin;
SELECT * FROM t1 for share;
call show_locks();
commit;
begin;
select uk_col, id from t1 force index(uk_col) for share;
call show_locks();
commit;

--echo # Enable purging to clean up old versions and delete-marked records
SET GLOBAL innodb_purge_run_now = ON;
--source include/wait_innodb_all_purged.inc

--echo # Create some new records with same UK values as deleted/updated records
INSERT INTO t1 VALUES (6, 20, 'Reused UK value from deleted id=2');
INSERT INTO t1 VALUES (7, NULL, 'Another NULL value');
INSERT INTO t1 VALUES (8, 25, 'UK value from updated record');

--echo # Verify that purging has cleaned up old versions
--connection con1
begin;
SELECT * FROM t1 ORDER BY id for share;
call show_locks();
commit;
begin;
select uk_col, id from t1 force index(uk_col) for share;
call show_locks();
commit;

--echo # Test that unique constraint still works properly after purging
--error ER_DUP_ENTRY
INSERT INTO t1 VALUES (9, 10, 'Should fail - duplicate UK');

--echo # Test index efficiency after purge
EXPLAIN SELECT * FROM t1 WHERE uk_col = 10;
SELECT * FROM t1 WHERE uk_col = 10;

EXPLAIN SELECT * FROM t1 WHERE uk_col IS NULL;
SELECT * FROM t1 WHERE uk_col IS NULL;

--echo # Drop the table
DROP TABLE t1;

--echo
--echo # PART 2: Test purging with flashback area enabled
--echo
--connection default
set opt_flashback_area = 1; 
set global innodb_purge_stop_now=on;

CREATE TABLE t2 (
  id INT PRIMARY KEY,
  uk_col INT,
  data VARCHAR(50),
  UNIQUE KEY (uk_col)
) ENGINE=InnoDB;
select * from information_schema.innodb_table_status where table_name='t2';

--source suite/innodb_gcn/include/init_conn_base_seq.inc

--echo # Insert data with NULL and non-NULL values in the unique key
xa start 'XID(1,1)';
INSERT INTO t2 VALUES (1, 10, 'Data 1');
INSERT INTO t2 VALUES (2, 20, 'Data 2');
INSERT INTO t2 VALUES (3, NULL, 'NULL data 1');
INSERT INTO t2 VALUES (4, NULL, 'NULL data 2');
INSERT INTO t2 VALUES (5, 30, 'Data 3');
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq =@base_seq + 10;
xa commit 'XID(1,1)';

--echo # Create versions for purging by updating records
xa start 'XID(1,1)';
UPDATE t2 SET id = 11 WHERE uk_col = 10;
UPDATE t2 SET id = 15 WHERE uk_col = 30;
UPDATE t2 SET uk_col = 25 WHERE id = 2;
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq =@base_seq + 20;
xa commit 'XID(1,1)';

--echo # Delete some records to create delete-marked records
xa start 'XID(1,1)';
DELETE FROM t2 WHERE id IN (2, 4);
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq =@base_seq + 30;
xa commit 'XID(1,1)';

--echo # Current data after updates and deletes
--connection con1
begin;
SELECT * FROM t2 ORDER BY id for share;
call show_locks();
commit;
begin;
select uk_col, id from t2 force index(uk_col) for share;
call show_locks();
commit;

--echo # Create some new records with same UK values as deleted/updated records
xa start 'XID(1,1)';
INSERT INTO t2 VALUES (6, 20, 'Reused UK value from deleted id=2');
INSERT INTO t2 VALUES (7, NULL, 'Another NULL value');
INSERT INTO t2 VALUES (8, 25, 'UK value from updated record');
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
--eval set innodb_commit_seq = $global_base_seq + 40
xa commit 'XID(1,1)';

--echo # Enable purging to clean up old versions but maintain flashback history
SET GLOBAL innodb_purge_run_now = ON;
--source include/wait_innodb_all_purged.inc

--echo # Current data after inserts
begin;
SELECT * FROM t2 ORDER BY id for share;
call show_locks();
commit;
begin;
select uk_col, id from t2 force index(uk_col) for share;
call show_locks();
commit;

--connection default

--echo # Verify flashback query still works after purge
--error ER_SNAPSHOT_TOO_OLD
select uk_col, id from t2 as of gcn @base_seq + 1 force index(uk_col);

set query_via_flashback_area = 1;
select * from t2 as of gcn @base_seq + 1;

--error ER_SNAPSHOT_TOO_OLD
select uk_col, id from t2 as of gcn @base_seq + 11 force index(uk_col);

set query_via_flashback_area = 1;
select * from t2 as of gcn @base_seq + 11;

--error ER_SNAPSHOT_TOO_OLD
select uk_col, id from t2 as of gcn @base_seq + 21 force index(uk_col);

set query_via_flashback_area = 1;
select * from t2 as of gcn @base_seq + 21;

--error ER_SNAPSHOT_TOO_OLD
select uk_col, id from t2 as of gcn @base_seq + 31 force index(uk_col);

set query_via_flashback_area = 1;
select * from t2 as of gcn @base_seq + 31;

select uk_col, id from t2 as of gcn @base_seq + 41 force index(uk_col);
select * from t2 as of gcn @base_seq + 41;

--echo # Drop the table
DROP TABLE t2;

--echo # Clean up
--connection default
--disconnect con1

SET GLOBAL innodb_stats_auto_recalc = @old_innodb_stats_auto_recalc;
SET GLOBAL transaction_isolation = @old_transaction_isolation;
SET GLOBAL opt_flashback_area = default;
SET GLOBAL innodb_undo_retention = default;
set global innodb_txn_retention = default;
SET GLOBAL opt_index_format_panda_enabled=@old_opt_index_format_panda_enabled;
SET GLOBAL innodb_purge_run_now = ON;

--source ../../innodb/include/cleanup_show_locks.inc
