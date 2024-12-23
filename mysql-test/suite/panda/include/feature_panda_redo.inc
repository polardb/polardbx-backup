### Purpose ###
#
# This inc file is invoked from lizard.feature_panda_redo test case.
#
# We check that the redo logs are written and applied correctly 
# when panda index is enabled and disabled.
#
#
### Parameters ###
#
# $EXTRA_ARGS               extra arguments for mysqld
#

--source include/have_debug.inc

--echo #
--echo # Test redo log when bringing in panda index.
--echo #

let $number_of_formats= 3;
let $i= 1;

--echo # simple insert
while ($i <= $number_of_formats)
{
  --let $row_format = `SELECT CASE $i WHEN 1 THEN 'DYNAMIC' WHEN 2 THEN 'REDUNDANT' WHEN 3 THEN 'COMPACT'  END`
  --echo $row_format;
  --let $PREPARE_STATEMENTS = CREATE TABLE t1 (a INT NOT NULL AUTO_INCREMENT PRIMARY KEY, b INT, c INT NOT NULL, INDEX(b), UNIQUE KEY(c)) ROW_FORMAT=$row_format;
  --let $PRODUCE_REDO_STATEMENTS = INSERT INTO t1 VALUES (1,1,1); UPDATE t1 SET c=3 where c=1;
  --let $CLEANUP_STATEMENTS = SHOW CREATE TABLE t1; SELECT * FROM t1; DROP TABLE IF EXISTS t1;
  --source suite/panda/include/feature_panda_redo_func.inc
  inc $i;
}

--echo # simple delete
let $i= 1;
while ($i <= $number_of_formats)
{
  --let $row_format = `SELECT CASE $i WHEN 1 THEN 'DYNAMIC' WHEN 2 THEN 'REDUNDANT' WHEN 3 THEN 'COMPACT'  END`
  --echo $row_format;
  --let $PREPARE_STATEMENTS = CREATE TABLE t1 (a INT NOT NULL AUTO_INCREMENT PRIMARY KEY, b INT, c INT NOT NULL, INDEX(b), UNIQUE KEY(c)) ROW_FORMAT=$row_format;INSERT INTO t1 VALUES (1,1,1);
  --let $PRODUCE_REDO_STATEMENTS = DELETE FROM t1 WHERE c=1;
  --let $CLEANUP_STATEMENTS = SHOW CREATE TABLE t1; SELECT * FROM t1; DROP TABLE IF EXISTS t1;
  --source suite/panda/include/feature_panda_redo_func.inc
  inc $i;
}

--echo # update (delete and insert)
let $i= 1;
while ($i <= $number_of_formats)
{
  --let $row_format = `SELECT CASE $i WHEN 1 THEN 'DYNAMIC' WHEN 2 THEN 'REDUNDANT' WHEN 3 THEN 'COMPACT'  END`
  --echo $row_format;
  --let $PREPARE_STATEMENTS = CREATE TABLE t1 (a INT NOT NULL AUTO_INCREMENT PRIMARY KEY, b INT, c INT NOT NULL, INDEX(b), UNIQUE KEY(c)) ROW_FORMAT=$row_format;INSERT INTO t1 VALUES (1,1,1);
  --let $PRODUCE_REDO_STATEMENTS = UPDATE t1 SET c=3 where c=1;
  --let $CLEANUP_STATEMENTS = SHOW CREATE TABLE t1; SELECT * FROM t1; DROP TABLE IF EXISTS t1;
  --source suite/panda/include/feature_panda_redo_func.inc
  inc $i;
}

--echo # update (inplace)
let $i= 1;
while ($i <= $number_of_formats)
{
  --let $row_format = `SELECT CASE $i WHEN 1 THEN 'DYNAMIC' WHEN 2 THEN 'REDUNDANT' WHEN 3 THEN 'COMPACT'  END`
  --echo $row_format;
  --let $PREPARE_STATEMENTS = CREATE TABLE t1 (a INT NOT NULL AUTO_INCREMENT PRIMARY KEY, b INT, c INT NOT NULL, INDEX(b), UNIQUE KEY(c)) ROW_FORMAT=$row_format;INSERT INTO t1 VALUES (1,1,1);
  --let $PRODUCE_REDO_STATEMENTS = UPDATE t1 SET a=3 where a=1;
  --let $CLEANUP_STATEMENTS = SHOW CREATE TABLE t1; SELECT * FROM t1; DROP TABLE IF EXISTS t1;
  --source suite/panda/include/feature_panda_redo_func.inc
  inc $i;
}

--echo # insert (update del-mark)
let $i= 1;
while ($i <= $number_of_formats)
{
  --let $row_format = `SELECT CASE $i WHEN 1 THEN 'DYNAMIC' WHEN 2 THEN 'REDUNDANT' WHEN 3 THEN 'COMPACT'  END`
  --echo $row_format;
  --let $PREPARE_STATEMENTS = CREATE TABLE t1 (a INT NOT NULL AUTO_INCREMENT PRIMARY KEY, b INT, c INT NOT NULL, INDEX(b), UNIQUE KEY(c)) ROW_FORMAT=$row_format;INSERT INTO t1 VALUES (1,1,1);
  --let $PRODUCE_REDO_STATEMENTS = BEGIN; DELETE FROM t1 WHERE c=1; INSERT INTO t1 VALUES (2,2,1); COMMIT;
  --let $CLEANUP_STATEMENTS = SHOW CREATE TABLE t1; SELECT * FROM t1; DROP TABLE IF EXISTS t1;
  --source suite/panda/include/feature_panda_redo_func.inc
  inc $i;
}
