--source include/have_debug.inc

connect (read_con,localhost,root,,);
connection default;

set opt_index_format_hippo_enabled=off;

DELIMITER |;
CREATE PROCEDURE populate_t1()
BEGIN
        DECLARE i int DEFAULT 1;

        START TRANSACTION;
        WHILE (i <= 10000) DO
                INSERT INTO t1 VALUES (i, i, i, repeat('a', 500));
                SET i = i + 1;
        END WHILE;
        COMMIT;
END|
DELIMITER ;|

create table dummy_table (id int primary key);
insert into dummy_table values (1);

--echo #####################################
--echo # Test: Normal Table
--echo #####################################
EVAL
CREATE TABLE t1 (
  c1 int NOT NULL,
  c2 int NOT NULL,
  c3 int NOT NULL,
  pad $PADTYPE,
  primary key (c1),
  unique key (c2),
  unique key (c3, pad)
) character set latin1;

CALL populate_t1();
checksum table t1;

--connection read_con
set session transaction_isolation = 'repeatable-read';
begin;
# start read view
select * from dummy_table;

--connection default
LET $MYSQLD_DATADIR = `SELECT @@datadir`;
flush table t1 for export;
--copy_file $MYSQLD_DATADIR/test/t1.ibd $MYSQLTEST_VARDIR/tmp/t1.ibd
--copy_file $MYSQLD_DATADIR/test/t1.cfg $MYSQLTEST_VARDIR/tmp/t1.cfg
unlock tables;

drop table t1;

EVAL
CREATE TABLE t1 (
  c1 int NOT NULL,
  c2 int NOT NULL,
  c3 int NOT NULL,
  pad $PADTYPE,
  primary key (c1),
  unique key (c2)
) character set latin1;
alter table t1 discard tablespace;

SET opt_index_format_panda_enabled=off;
--disable_warnings
CREATE UNIQUE INDEX c3 ON t1(c3, pad);
--enable_warnings

--copy_file $MYSQLTEST_VARDIR/tmp/t1.ibd $MYSQLD_DATADIR/test/t1.ibd
--copy_file $MYSQLTEST_VARDIR/tmp/t1.cfg $MYSQLD_DATADIR/test/t1.cfg
--error ER_TABLE_SCHEMA_MISMATCH
alter table t1 import tablespace;

alter table t1 drop index c3;
SET opt_index_format_panda_enabled=on;
--disable_warnings
CREATE UNIQUE INDEX c3 ON t1(c3, pad);
--enable_warnings

alter table t1 import tablespace;
checksum table t1;

--connection read_con
--error ER_TABLE_DEF_CHANGED
select c2 from t1 where c2 = 1;
commit;

--connection default
drop table t1;
--remove_file $MYSQLTEST_VARDIR/tmp/t1.ibd
--remove_file $MYSQLTEST_VARDIR/tmp/t1.cfg

--echo #####################################
--echo # Test: Common ways to expand capacity through partition tables
--echo #####################################
EVAL
CREATE TABLE t1 (
  c1 int NOT NULL,
  c2 int NOT NULL,
  c3 int NOT NULL,
  pad $PADTYPE,
  unique key (c1),
  unique key (c1, pad)
) ENGINE=InnoDB AUTO_INCREMENT=0 character set latin1
PARTITION BY RANGE(c1) (
    PARTITION p0 VALUES LESS THAN (5000),
    PARTITION p1 VALUES LESS THAN (8000),
    PARTITION p2 VALUES LESS THAN (20000)
);
CALL populate_t1();
select sum(c1) from t1 where c1 < 5000;

--connection read_con
set session transaction_isolation = 'repeatable-read';
begin;
select * from dummy_table;

--connection default
FLUSH TABLE t1 FOR EXPORT;
--copy_file $MYSQLD_DATADIR/test/t1#p#p0.ibd $MYSQLTEST_VARDIR/tmp/t1.ibd
--copy_file $MYSQLD_DATADIR/test/t1#p#p0.cfg $MYSQLTEST_VARDIR/tmp/t1.cfg

unlock tables;
drop table t1;

EVAL
CREATE TABLE t1 (
  c1 int NOT NULL,
  c2 int NOT NULL,
  c3 int NOT NULL,
  pad $PADTYPE,
  unique key (c1)
) ENGINE=InnoDB AUTO_INCREMENT=0 character set latin1;
alter table t1 discard tablespace;

SET opt_index_format_panda_enabled=off;
--disable_warnings
CREATE UNIQUE INDEX c1_2 ON t1(c1, pad);
--enable_warnings

--move_file $MYSQLTEST_VARDIR/tmp/t1.ibd $MYSQLD_DATADIR/test/t1.ibd
--move_file $MYSQLTEST_VARDIR/tmp/t1.cfg $MYSQLD_DATADIR/test/t1.cfg
--error ER_TABLE_SCHEMA_MISMATCH
alter table t1 import tablespace;

alter table t1 drop index c1_2;
SET opt_index_format_panda_enabled=on;
--disable_warnings
CREATE UNIQUE INDEX c1_2 ON t1(c1, pad);
--enable_warnings

alter table t1 import tablespace;
select sum(c1) from t1;

--connection read_con
set session transaction_isolation = 'repeatable-read';
--error ER_TABLE_DEF_CHANGED
select c1 from t1 where c1 = 100;
commit;
disconnect read_con;

--connection default
drop table t1;

--echo #####################################
--echo # Test: Import from old version
--echo #####################################
SET opt_index_format_panda_enabled=off;
EVAL
CREATE TABLE t1 (
  c1 int NOT NULL,
  c2 int NOT NULL,
  c3 int NOT NULL,
  pad $PADTYPE,
  primary key (c1),
  unique key (c2)
) character set latin1;
alter table t1 discard tablespace;

SET opt_index_format_panda_enabled=on;
--disable_warnings
CREATE UNIQUE INDEX c3 ON t1(c3, pad);
--enable_warnings

--copy_file $MYSQLTEST_VARDIR/std_data/$OLD_V7_DATA.zip $MYSQL_TMP_DIR/$OLD_V7_DATA.zip
--file_exists $MYSQL_TMP_DIR/$OLD_V7_DATA.zip

--exec unzip -qo $MYSQL_TMP_DIR/$OLD_V7_DATA.zip -d $MYSQL_TMP_DIR/$OLD_V7_DATA

--move_file $MYSQL_TMP_DIR/$OLD_V7_DATA/t1.ibd $MYSQLD_DATADIR/test/t1.ibd
--move_file $MYSQL_TMP_DIR/$OLD_V7_DATA/t1.cfg $MYSQLD_DATADIR/test/t1.cfg
--error ER_TABLE_SCHEMA_MISMATCH
alter table t1 import tablespace;

alter table t1 drop index c3;
SET opt_index_format_panda_enabled=off;
--disable_warnings
CREATE UNIQUE INDEX c3 ON t1(c3, pad);
--enable_warnings

alter table t1 import tablespace;
checksum table t1;

drop table t1;
drop table dummy_table;
DROP PROCEDURE populate_t1;

--remove_file $MYSQL_TMP_DIR/$OLD_V7_DATA.zip
--force-rmdir $MYSQL_TMP_DIR/$OLD_V7_DATA

