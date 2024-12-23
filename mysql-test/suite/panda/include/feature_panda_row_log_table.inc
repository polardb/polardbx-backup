####### row log table ###########

--source include/have_debug.inc
--source ../../innodb/include/prepare_show_locks.inc

connect (con1,localhost,root,,);
  CALL register_connection("con1");
connect (con2,localhost,root,,);
  CALL register_connection("con2");

SET GLOBAL innodb_lock_wait_timeout = 1;
SET innodb_lock_wait_timeout = 1;
SET GLOBAL innodb_purge_stop_now = ON;

SELECT @@innodb_page_size;
LET $PAGE_SIZE = `SELECT @@innodb_page_size`;

connection default;
delimiter |;
CREATE PROCEDURE table_t1_creation()
BEGIN
  DECLARE i INT DEFAULT 1;
  DECLARE num INT DEFAULT 7;
  DROP TABLE IF EXISTS t1;
  CREATE TABLE t1 (
    a int NOT NULL,
    b int NOT NULL,
    c int NOT NULL,
    pad varchar(8192),
    PRIMARY KEY(a),
    UNIQUE KEY (b)
  ) ENGINE=innodb AUTO_INCREMENT=0;
  WHILE i <= num DO
    INSERT INTO t1 VALUES (i, i, i, REPEAT('a',3000));
    SET i = i + 1;
  END WHILE;
END| 
delimiter ;|


--echo # Case 1: PK duplicate
--echo # connection con2
connection con2;
SET opt_index_format_panda_enabled = TRUE;
call table_t1_creation();

--echo # Make alter table wait
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_table_apply1_before SIGNAL s1 WAIT_FOR s2';

--echo # Rebuild the table
--send ALTER TABLE t1 DROP PRIMARY KEY, ADD PRIMARY KEY (c), ALGORITHM=INPLACE, LOCK=NONE

--echo # connection con1
connection con1;

SET DEBUG_SYNC = 'now WAIT_FOR s1';

# Produce row_table_log.
BEGIN;
select a,b,c from t1;
DELETE FROM t1 where b=3;
INSERT INTO t1 VALUES (0, 3, 0, REPEAT('a',3000));
INSERT INTO t1 VALUES (9, 9, 9, REPEAT('a',3000));
UPDATE t1 SET c=100 where b=9;
--error ER_DUP_ENTRY
INSERT INTO t1 VALUES (9, 10, 10, REPEAT('a',3000));
INSERT INTO t1 VALUES (10, 10, 100, REPEAT('a',3000));
select a,b,c from t1;
COMMIT;

--echo # Let Alter table continue
SET DEBUG_SYNC = 'now SIGNAL s2';

--echo # connection con2
connection con2;
--error ER_DUP_ENTRY
--reap
select a,b,c from t1;
select * from INFORMATION_SCHEMA.INNODB_INDEX_STATUS where table_name='t1';
DROP TABLE t1;

--echo # Case 2: UK duplicate
--echo # connection con2
connection con2;
SET opt_index_format_panda_enabled = TRUE;
call table_t1_creation();

--echo # Make alter table wait
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_table_apply1_before SIGNAL s1 WAIT_FOR s2';

--echo # Rebuild the table
SET opt_index_format_panda_enabled = FALSE;
--send ALTER TABLE t1 DROP PRIMARY KEY, ADD PRIMARY KEY (c), ALGORITHM=INPLACE, LOCK=NONE

--echo # connection con1
connection con1;

SET DEBUG_SYNC = 'now WAIT_FOR s1';

# produce row_table_log.
BEGIN;
select a,b,c from t1;
DELETE FROM t1 where b=3;
INSERT INTO t1 VALUES (9, 9, 9, REPEAT('a',3000));
UPDATE t1 SET c=100 where b=9;
--error ER_DUP_ENTRY
INSERT INTO t1 VALUES (9, 10, 10, REPEAT('a',3000)); # no row log 
--error ER_DUP_ENTRY
INSERT INTO t1 VALUES (10, 9, 10, REPEAT('a',3000)); # insert + delete row log
select a,b,c from t1;
COMMIT;

--echo # Let Alter table continue
SET DEBUG_SYNC = 'now SIGNAL s2';

--echo # connection con2
connection con2;
# If `$PAGE_SIZE` is 4096, the 'pad' column will be treated as a LOB field.
# During rollback, it gets purged and won't be applied in the row-log-apply phase
# due to DB_MISSING_HISTORY errors. This prevents ER_DUP_ENTRY conflicts
# and allows the DDL operation to succeed.
IF($PAGE_SIZE==16384)
{
  --error ER_DUP_ENTRY
}
--reap
select a,b,c from t1;
select * from INFORMATION_SCHEMA.INNODB_INDEX_STATUS where table_name='t1';
DROP TABLE t1;

--echo # Case 3: Standard UK 
--echo # connection con2
connection con2;
SET opt_index_format_panda_enabled = FALSE;
call table_t1_creation();

# delete-mark records
select * from INFORMATION_SCHEMA.INNODB_INDEX_STATUS where table_name='t1';
INSERT INTO t1 VALUES (11, 11, 11, REPEAT('a',3000));
UPDATE t1 SET a=12 where b=11;
UPDATE t1 SET a=13 where b=11;
UPDATE t1 SET a=14 where b=11;
UPDATE t1 SET a=15 where b=11;
BEGIN;
SELECT b, a FROM t1 WHERE b> 10 FOR SHARE;
CALL show_locks();
COMMIT;

--echo # Make alter table wait
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_table_apply1_before SIGNAL s1 WAIT_FOR s2';

--echo # Rebuild the table
--send ALTER TABLE t1 DROP PRIMARY KEY, ADD PRIMARY KEY (c), ALGORITHM=INPLACE, LOCK=NONE

--echo # connection con1
connection con1;

SET DEBUG_SYNC = 'now WAIT_FOR s1';

# produce row_table_log.
BEGIN;
select a,b,c from t1;
DELETE FROM t1 where b=3;
INSERT INTO t1 VALUES (9, 9, 9, REPEAT('a',3000));
UPDATE t1 SET c=100 where b=9;
--error ER_DUP_ENTRY
INSERT INTO t1 VALUES (9, 10, 10, REPEAT('a',3000));
select a,b,c from t1;
COMMIT;

INSERT INTO t1 VALUES (12, 12, 12, REPEAT('a',3000));
UPDATE t1 SET a=13 where b=12;
UPDATE t1 SET a=14 where b=12;
BEGIN;
SELECT b, a FROM t1 WHERE b> 10 FOR SHARE;
COMMIT;

--echo # Let Alter table continue
SET DEBUG_SYNC = 'now SIGNAL s2';

--echo # connection con2
connection con2;
--reap
select a,b,c from t1;
select * from INFORMATION_SCHEMA.INNODB_INDEX_STATUS where table_name='t1';
BEGIN;
SELECT b, a FROM t1 WHERE b> 10 FOR SHARE;
CALL show_locks();
COMMIT;
DROP TABLE t1;

--echo # Case 4: Panda UK 
--echo # connection con2
connection con2;
SET opt_index_format_panda_enabled = TRUE;
call table_t1_creation();

# delete-mark records
select * from INFORMATION_SCHEMA.INNODB_INDEX_STATUS where table_name='t1';
INSERT INTO t1 VALUES (11, 11, 11, REPEAT('a',3000));
UPDATE t1 SET a=12 where b=11;
UPDATE t1 SET a=13 where b=11;
UPDATE t1 SET a=14 where b=11;
UPDATE t1 SET a=15 where b=11;
BEGIN;
SELECT b, a FROM t1 WHERE b> 10 FOR SHARE;
CALL show_locks();
COMMIT;

--echo # Make alter table wait
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_table_apply1_before SIGNAL s1 WAIT_FOR s2';

--echo # Rebuild the table
SET opt_index_format_panda_enabled = TRUE;
--send ALTER TABLE t1 DROP PRIMARY KEY, ADD PRIMARY KEY (c), ALGORITHM=INPLACE, LOCK=NONE

--echo # connection con1
connection con1;

SET DEBUG_SYNC = 'now WAIT_FOR s1';

# produce row_table_log.
BEGIN;
select a,b,c from t1;
DELETE FROM t1 where b=3;
INSERT INTO t1 VALUES (9, 9, 9, REPEAT('a',3000));
UPDATE t1 SET c=100 where b=9;
--error ER_DUP_ENTRY
INSERT INTO t1 VALUES (9, 10, 10, REPEAT('a',3000));
select a,b,c from t1;
COMMIT;

INSERT INTO t1 VALUES (12, 12, 12, REPEAT('a',3000));
UPDATE t1 SET a=13 where b=12;
UPDATE t1 SET a=14 where b=12;
UPDATE t1 SET a=16 where b=12;
UPDATE t1 SET a=17 where b=12;
BEGIN;
SELECT b, a FROM t1 WHERE b> 10 FOR SHARE;
COMMIT;

--echo # Let Alter table continue
SET DEBUG_SYNC = 'now SIGNAL s2';

--echo # connection con2
connection con2;
--reap
select a,b,c from t1;
select * from INFORMATION_SCHEMA.INNODB_INDEX_STATUS where table_name='t1';
BEGIN;
SELECT b, a FROM t1 WHERE b> 10 FOR SHARE;
CALL show_locks();
COMMIT;
DROP TABLE t1;

--echo # Case 5: row log applied
--echo # connection con2
connection con2;
SET opt_index_format_panda_enabled = TRUE;
call table_t1_creation();

select * from INFORMATION_SCHEMA.INNODB_INDEX_STATUS where table_name='t1';
INSERT INTO t1 VALUES (11, 11, 11, REPEAT('a',3000));
UPDATE t1 SET a=12 where b=11;
UPDATE t1 SET a=13 where b=11;
UPDATE t1 SET a=14 where b=11;
UPDATE t1 SET a=15 where b=11;
BEGIN;
SELECT b, a FROM t1 WHERE b> 10 FOR SHARE;
CALL show_locks();
COMMIT;

--echo # Make alter table wait
let $con2_id= `SELECT CONNECTION_ID()`;
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'commit_inplace_after_index_build SIGNAL s1 WAIT_FOR s2';

--echo # Rebuild the table
SET opt_index_format_panda_enabled = TRUE;
--send ALTER TABLE t1 DROP PRIMARY KEY, ADD PRIMARY KEY (c), ALGORITHM=INPLACE, LOCK=NONE

--echo # connection con1
connection con1;

SET DEBUG_SYNC = 'now WAIT_FOR s1';
# block DML 
--disable_query_log
--replace_regex /#sql-[0-9a-zA-Z_-]*/#sql-temporary#/
--eval SELECT OBJECT_TYPE, OBJECT_SCHEMA, OBJECT_NAME, COLUMN_NAME,	LOCK_TYPE, LOCK_DURATION, LOCK_STATUS FROM performance_schema.metadata_locks WHERE OWNER_THREAD_ID = (SELECT THREAD_ID FROM performance_schema.threads WHERE PROCESSLIST_ID = $con2_id);
--enable_query_log
--echo # Let Alter table continue
SET DEBUG_SYNC = 'now SIGNAL s2';

--echo # connection con2
connection con2;
--reap
select a,b,c from t1;
select * from INFORMATION_SCHEMA.INNODB_INDEX_STATUS where table_name='t1';
BEGIN;
SELECT b, a FROM t1 WHERE b> 10 FOR SHARE;
CALL show_locks();
COMMIT;
DROP TABLE t1;

connection default;

disconnect con1;
disconnect con2;
DROP PROCEDURE table_t1_creation;
SET GLOBAL innodb_purge_run_now = ON;
SET DEBUG_SYNC = 'RESET';
SET DEBUG = '';
SET GLOBAL innodb_lock_wait_timeout = default;
--source ../../innodb/include/cleanup_show_locks.inc
