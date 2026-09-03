--source include/have_debug.inc

--echo #
--echo # Test page_types in dd and in storage are consistent with all kinds of ddl.
--echo #

--let $restart_parameters=restart:--loose_innodb_lizard_stat_enabled=1

set global innodb_lizard_stat_enabled=on;
set opt_index_format_panda_enabled=true;
set opt_index_format_hippo_enabled=false;
CREATE TABLE t1 (
  a int NOT NULL,
  b int NOT NULL,
  c int NOT NULL,
  pad varchar(8192),
  primary key (a),
  UNIQUE KEY b (b,a)
) ENGINE=InnoDB AUTO_INCREMENT=0
PARTITION BY RANGE(a) (
    PARTITION p0 VALUES LESS THAN (3),
    PARTITION p1 VALUES LESS THAN (5),
    PARTITION p2 VALUES LESS THAN (20)
);
--let $FULL_TABLE_NAME=t1#p#p0
--let $INDEX_COL_MIN_VAL=0
--let $INDEX_COL_MAX_VAL=2
--let $IS_PARTITION=1
--let $PK_COL=a
insert into t1 values (1,1,1,'11111');
insert into t1 values (2,2,2,'22222');
insert into t1 values (3,3,3,'33333');
insert into t1 values (4,4,4,'44444');
insert into t1 values (5,5,5,'55555');
insert into t1 values (6,6,6,'66666');
insert into t1 values (7,7,7,'77777');
insert into t1 values (8,8,8,'88888');
insert into t1 values (9,9,9,'99999');

--echo # index b stays panda index.
--let $SCHEMA_NAME=test
--let $TABLE_NAME=t1
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc

# ----------------------------------------------------------------------------------------------------- #
--echo # create new index b_c within panda_opt =false, b_c stays normal uk, b's stays panda index.
SET opt_index_format_panda_enabled=false;
CREATE UNIQUE INDEX b_c ON t1(b,c,a);
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--echo # the following all kinds of ddl test case unit assume that at the beginning, index b is panda index and index b_c isn't.
# ----------------------------------------------------------------------------------------------------- #


# ------------------------------------------------------------------------------------------------------------------------- #
# ####
# The following cases are testing partition.
# ####
# ------------------------------------------------------------------------------------------------------------------------- #
--echo # Test export and import partition.
CREATE DATABASE panda_tmp;
# First, create a table with index b and b_c both panda enabled.
set opt_index_format_panda_enabled=true;
set opt_index_format_hippo_enabled=false;
CREATE TABLE panda_tmp.t1 (
  a int NOT NULL,
  b int NOT NULL,
  c int NOT NULL,
  pad varchar(8192),
  primary key (a),
  UNIQUE KEY b(b,a),
  UNIQUE KEY b_c (b,c,a)
) ENGINE=InnoDB AUTO_INCREMENT=0
PARTITION BY RANGE(a) (
    PARTITION p0 VALUES LESS THAN (3),
    PARTITION p1 VALUES LESS THAN (5),
    PARTITION p2 VALUES LESS THAN (20)
);
ALTER TABLE panda_tmp.t1 DISCARD PARTITION p0 TABLESPACE;

FLUSH TABLE t1 FOR EXPORT;
LET $MYSQLD_DATADIR = `SELECT @@datadir`;
--copy_file $MYSQLD_DATADIR/test/t1#p#p0.ibd $MYSQLTEST_VARDIR/tmp/t1#p#p0.ibd
--copy_file $MYSQLD_DATADIR/test/t1#p#p0.cfg $MYSQLTEST_VARDIR/tmp/t1#p#p0.cfg
UNLOCK TABLES;
--copy_file $MYSQLTEST_VARDIR/tmp/t1#p#p0.ibd $MYSQLD_DATADIR/panda_tmp/t1#p#p0.ibd
--copy_file $MYSQLTEST_VARDIR/tmp/t1#p#p0.cfg $MYSQLD_DATADIR/panda_tmp/t1#p#p0.cfg

--error ER_TABLE_SCHEMA_MISMATCH
ALTER TABLE panda_tmp.t1 IMPORT PARTITION p0 TABLESPACE;

# alter table with index b and b_c both panda disabled.
ALTER TABLE panda_tmp.t1 DROP INDEX b, DROP INDEX b_c;
SET opt_index_format_panda_enabled=false;
ALTER TABLE panda_tmp.t1 ADD UNIQUE INDEX b_c (b,c,a), ADD UNIQUE INDEX b (b,a);
--error ER_TABLE_SCHEMA_MISMATCH
ALTER TABLE panda_tmp.t1 IMPORT PARTITION p0 TABLESPACE;

SET opt_index_format_panda_enabled=true;
ALTER TABLE panda_tmp.t1 DROP INDEX b;
ALTER TABLE panda_tmp.t1 ADD UNIQUE INDEX b (b,a);

--remove_file $MYSQLD_DATADIR/panda_tmp/t1#p#p0.cfg
--error ER_TABLE_CFG_MISSING
ALTER TABLE panda_tmp.t1 IMPORT PARTITION p0 TABLESPACE;
--copy_file $MYSQLTEST_VARDIR/tmp/t1#p#p0.cfg $MYSQLD_DATADIR/panda_tmp/t1#p#p0.cfg
ALTER TABLE panda_tmp.t1 IMPORT PARTITION p0 TABLESPACE;

--remove_file $MYSQLTEST_VARDIR/tmp/t1#p#p0.cfg
--remove_file $MYSQLTEST_VARDIR/tmp/t1#p#p0.ibd
DROP DATABASE panda_tmp;

--echo # Test ADD PARTITION
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 ADD PARTITION (PARTITION p3 VALUES LESS THAN (30));
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
insert into t1 values (25,25,25,'25252525');
--source include/restart_mysqld.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc

--echo # Test DROP PARTITION
SET opt_index_format_panda_enabled=false;
SET opt_index_format_hippo_enabled=false;
ALTER TABLE t1 DROP PARTITION p3;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

--echo # Test TRUNCATE PARTITION
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 TRUNCATE PARTITION p2;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

--echo # Test REORGANIZE PARTITION
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 REORGANIZE PARTITION p1 INTO (PARTITION p1 VALUES LESS THAN (4), PARTITION p1a VALUES LESS THAN (5));
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

--echo # Test EXCHANGE PARTITION
#Before exchange, p2's index b is panda, b_c is not.
insert into t1 values (9,9,9,'99999');
--let $FULL_TABLE_NAME=t1#p#p2
--let $TABLE_NAME=t1
--let $INDEX_COL_MIN_VAL=5
--let $INDEX_COL_MAX_VAL=20
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=false;
create table exchange_table (a int, b int not null, c int not null, pad varchar(8192), primary key (a),UNIQUE key b(b,a),UNIQUE key `b_c` (b,c,a)) engine=innodb;
insert into exchange_table values (8,8,8,'88888');
ALTER TABLE t1 EXCHANGE PARTITION p2 WITH TABLE exchange_table WITHOUT VALIDATION;
--let $FULL_TABLE_NAME=
--let $TABLE_NAME=exchange_table
--let $INDEX_COL_MIN_VAL=0
--let $INDEX_COL_MAX_VAL=100
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

--let $FULL_TABLE_NAME=t1#p#p2
--let $TABLE_NAME=t1
--let $INDEX_COL_MIN_VAL=5
--let $INDEX_COL_MAX_VAL=20
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $FULL_TABLE_NAME=t1#p#p2
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

# p0 doesn't change
--let $FULL_TABLE_NAME=t1#p#p0
--let $INDEX_COL_MIN_VAL=0
--let $INDEX_COL_MAX_VAL=2
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

DROP TABLE exchange_table;

--echo # Test ANALYZE PARTITION
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 ANALYZE PARTITION p0;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

--echo # Test CHECK PARTITION
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 CHECK PARTITION p0;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

--echo # Test OPTIMIZE PARTITION
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 OPTIMIZE PARTITION p0;
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

--echo # Test REBUILD PARTITION
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 REBUILD PARTITION p0;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

--echo # Test REPAIR PARTITION
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 REPAIR PARTITION p0;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

--echo # Test REMOVE PARTITIONING
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 REMOVE PARTITIONING;
--let $FULL_TABLE_NAME=
--let $TABLE_NAME=t1
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc


# ------------------------------------------------------------------------------------------------------------------------- #
# ####
# The following cases are from feature_panda_dd_consistent1.test
# ####
# ------------------------------------------------------------------------------------------------------------------------- #

DROP TABLE t1;
set opt_index_format_panda_enabled=true;
CREATE TABLE t1 (
  a int NOT NULL,
  b int NOT NULL,
  c int NOT NULL,
  pad varchar(8192),
  primary key (a),
  UNIQUE KEY b(b,a)
) ENGINE=InnoDB AUTO_INCREMENT=0
PARTITION BY RANGE(a) (
    PARTITION p0 VALUES LESS THAN (3),
    PARTITION p1 VALUES LESS THAN (5),
    PARTITION p2 VALUES LESS THAN (20)
);
--let $FULL_TABLE_NAME=t1#p#p0
insert into t1 values (1,1,1,'11111');
insert into t1 values (2,2,2,'22222');
insert into t1 values (3,3,3,'33333');
insert into t1 values (4,4,4,'44444');
insert into t1 values (5,5,5,'55555');
insert into t1 values (6,6,6,'66666');
insert into t1 values (7,7,7,'77777');
insert into t1 values (8,8,8,'88888');
insert into t1 values (9,9,9,'99999');
SET opt_index_format_panda_enabled=false;
CREATE UNIQUE INDEX b_c ON t1(b,c,a);

# ----------------------------------------------------------------------------------------------------- #
--echo # Export and Import test.
CREATE DATABASE panda_tmp;
# First, create a table with index b and b_c both panda enabled.
SET opt_index_format_panda_enabled=true;
set opt_index_format_hippo_enabled=false;
CREATE TABLE panda_tmp.t1 (
  a int NOT NULL,
  b int NOT NULL,
  c int NOT NULL,
  pad varchar(8192),
  primary key (a),
  UNIQUE KEY b(b,a),
  UNIQUE KEY b_c (b,c,a)
) ENGINE=InnoDB AUTO_INCREMENT=0
PARTITION BY RANGE(a) (
    PARTITION p0 VALUES LESS THAN (3),
    PARTITION p1 VALUES LESS THAN (5),
    PARTITION p2 VALUES LESS THAN (20)
);
ALTER TABLE panda_tmp.t1 DISCARD TABLESPACE;

FLUSH TABLE t1 FOR EXPORT;
LET $MYSQLD_DATADIR = `SELECT @@datadir`;
--copy_files_wildcard $MYSQLD_DATADIR/test/ $MYSQLTEST_VARDIR/tmp/ t1*.ibd
--copy_files_wildcard $MYSQLD_DATADIR/test/ $MYSQLTEST_VARDIR/tmp/ t1*.cfg
UNLOCK TABLES;
--copy_files_wildcard $MYSQLTEST_VARDIR/tmp/ $MYSQLD_DATADIR/panda_tmp/ t1*.ibd
--copy_files_wildcard $MYSQLTEST_VARDIR/tmp/ $MYSQLD_DATADIR/panda_tmp/ t1*.cfg

--error ER_TABLE_SCHEMA_MISMATCH
ALTER TABLE panda_tmp.t1 IMPORT TABLESPACE;

# alter table with index b and b_c both panda disabled.
ALTER TABLE panda_tmp.t1 DROP INDEX b, DROP INDEX b_c;
SET opt_index_format_panda_enabled=false;
ALTER TABLE panda_tmp.t1 ADD UNIQUE INDEX b_c (b,c,a), ADD UNIQUE INDEX b (b,a);
--error ER_TABLE_SCHEMA_MISMATCH
ALTER TABLE panda_tmp.t1 IMPORT TABLESPACE;

SET opt_index_format_panda_enabled=true;
ALTER TABLE panda_tmp.t1 DROP INDEX b;
ALTER TABLE panda_tmp.t1 ADD UNIQUE INDEX b (b,a);

--remove_file $MYSQLD_DATADIR/panda_tmp/t1#p#p0.cfg
--error ER_TABLE_CFG_MISSING
ALTER TABLE panda_tmp.t1 IMPORT TABLESPACE;
--copy_file $MYSQLTEST_VARDIR/tmp/t1#p#p0.cfg $MYSQLD_DATADIR/panda_tmp/t1#p#p0.cfg
ALTER TABLE panda_tmp.t1 IMPORT TABLESPACE;

--remove_files_wildcard $MYSQLTEST_VARDIR/tmp/ t1*.cfg
--remove_files_wildcard $MYSQLTEST_VARDIR/tmp/ t1*.ibd
DROP DATABASE panda_tmp;
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Add index with a new column e, index b and b_c stay stable.
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 ADD COLUMN e INT DEFAULT 1;
CREATE UNIQUE INDEX e_idx ON t1(e,a);
--let $INDEX_NAME=e_idx
--let $IS_PANDA=1
--let $INDEX_COL=e
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=e_idx
--let $IS_PANDA=1
--let $INDEX_COL=e
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 DROP INDEX e_idx;
ALTER TABLE t1 DROP COLUMN e;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # alter table drop column c, index b_c rebuild, index b stays stable.
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 DROP COLUMN c;
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=false;
SET opt_index_format_hippo_enabled=false;
ALTER TABLE t1 ADD COLUMN c int NOT NULL DEFAULT 1;
UPDATE t1 SET c=b;
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc


SET opt_index_format_panda_enabled=false;
SET opt_index_format_hippo_enabled=false;
ALTER TABLE t1 DROP INDEX b_c, ADD UNIQUE INDEX b_c (b,c,a);
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Add unique index b_unique, index b and b_c stay stable.
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 ADD UNIQUE INDEX b_unique (b,a);
--let $INDEX_NAME=b_unique
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b_unique
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 DROP INDEX b_unique;
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

--echo # ------------------------- Clean up --------------------------------------------------
--let $restart_parameters=
--let $FULL_TABLE_NAME=

