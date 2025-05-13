#
# $var_or_sea = var | sea
#
--source include/have_debug.inc

if ($var_or_sea==var) {
  --let $set_var_true=set opt_index_format_panda_enabled=true
  --let $set_var_false=set opt_index_format_panda_enabled=false
  --let $set_sea_true=
  --let $set_sea_false=
}
if ($var_or_sea==sea) {
  --let $set_var_true=set opt_index_format_panda_enabled=false
  --let $set_var_false=set opt_index_format_panda_enabled=true
  --let $set_sea_true= secondary_engine_attribute '{"panda index":"1"}'
  --let $set_sea_false= secondary_engine_attribute '{"panda index":"0"}'
}

--echo #
--echo # Test page_types in dd and in storage are consistent with all kinds of ddl.
--echo #

select @@innodb_page_size;
select @@innodb_default_row_format;
--echo # Check mysql.dd_properties
--let $pt=page_type=17855
SET DEBUG='+d,skip_dd_table_access_check';
--let $se_private_data=query_get_value(SELECT se_private_data FROM mysql.indexes WHERE TABLE_ID=1,se_private_data,1)
--eval SELECT SUBSTRING_INDEX(SUBSTRING_INDEX('$se_private_data', 'page_type=', -1), ';', 1) as page_type

SET DEBUG='-d,skip_dd_table_access_check';

--let $restart_parameters=restart:--loose_innodb_lizard_stat_enabled=1
set global innodb_lizard_stat_enabled=on;
set opt_index_format_panda_enabled=true;
--let $SCHEMA_NAME=test
--let $TABLE_NAME=t1
CREATE TABLE t1 (
  a int NOT NULL,
  b int NOT NULL,
  c int NOT NULL,
  pad varchar(8192),
  primary key (a),
  UNIQUE KEY (b)
) ENGINE=innodb AUTO_INCREMENT=0;
insert into t1 values (1,1,1,'11111');
insert into t1 values (2,2,2,'22222');
insert into t1 values (3,3,3,'33333');
insert into t1 values (4,4,4,'44444');
insert into t1 values (5,5,5,'55555');
insert into t1 values (6,6,6,'66666');
insert into t1 values (7,7,7,'77777');

--echo # index b stays panda index.
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--let $INDEX_COL_MIN_VAL=0
--let $INDEX_COL_MAX_VAL=100
--let $IS_PARTITION=0
--source suite/panda/include/panda_dd_consistent.inc

# ----------------------------------------------------------------------------------------------------- #
--echo # create new index b_c within panda =false, b_c stays normal uk, b stays panda index.
--eval $set_var_false
--eval CREATE UNIQUE INDEX b_c ON t1(b,c) $set_sea_false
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

# ----------------------------------------------------------------------------------------------------- #
--echo # Export and Import test.
CREATE DATABASE panda_tmp;
# First, create a table with index b and b_c both panda index.
SET opt_index_format_panda_enabled=true;
CREATE TABLE panda_tmp.t1 (
  a int NOT NULL,
  b int NOT NULL,
  c int NOT NULL,
  pad varchar(8192),
  primary key (a),
  UNIQUE KEY (b),
  UNIQUE KEY b_c (b,c)
) ENGINE=innodb AUTO_INCREMENT=0;
ALTER TABLE panda_tmp.t1 DISCARD TABLESPACE;

FLUSH TABLE t1 FOR EXPORT;
LET $MYSQLD_DATADIR = `SELECT @@datadir`;
--copy_file $MYSQLD_DATADIR/test/t1.ibd $MYSQLTEST_VARDIR/tmp/t1.ibd
--copy_file $MYSQLD_DATADIR/test/t1.cfg $MYSQLTEST_VARDIR/tmp/t1.cfg
UNLOCK TABLES;
--copy_file $MYSQLTEST_VARDIR/tmp/t1.ibd $MYSQLD_DATADIR/panda_tmp/t1.ibd
--copy_file $MYSQLTEST_VARDIR/tmp/t1.cfg $MYSQLD_DATADIR/panda_tmp/t1.cfg

--error ER_TABLE_SCHEMA_MISMATCH
ALTER TABLE panda_tmp.t1 IMPORT TABLESPACE;

# alter table with index b and b_c both panda disabled.
ALTER TABLE panda_tmp.t1 DROP INDEX b, DROP INDEX b_c;
--eval $set_var_false
--eval ALTER TABLE panda_tmp.t1 ADD UNIQUE INDEX b_c (b,c) $set_sea_false, ADD UNIQUE INDEX b (b) $set_sea_false;
--error ER_TABLE_SCHEMA_MISMATCH
ALTER TABLE panda_tmp.t1 IMPORT TABLESPACE;

SET opt_index_format_panda_enabled=true;
ALTER TABLE panda_tmp.t1 DROP INDEX b;
ALTER TABLE panda_tmp.t1 ADD UNIQUE INDEX b (b);

--remove_file $MYSQLD_DATADIR/panda_tmp/t1.cfg
--error ER_TABLE_CFG_MISSING
ALTER TABLE panda_tmp.t1 IMPORT TABLESPACE;
--copy_file $MYSQLTEST_VARDIR/tmp/t1.cfg $MYSQLD_DATADIR/panda_tmp/t1.cfg
ALTER TABLE panda_tmp.t1 IMPORT TABLESPACE;

--remove_file $MYSQLTEST_VARDIR/tmp/t1.cfg
--remove_file $MYSQLTEST_VARDIR/tmp/t1.ibd
DROP DATABASE panda_tmp;
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Add index with a new column e, index b and b_c stay stable.
ALTER TABLE t1 ADD COLUMN e INT DEFAULT NULL;
--eval $set_var_true
--eval CREATE UNIQUE INDEX e_idx ON t1(e) $set_sea_true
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
ALTER TABLE t1 ADD COLUMN c int DEFAULT NULL;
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


--eval $set_var_false
--eval ALTER TABLE t1 DROP INDEX b_c, ADD UNIQUE INDEX b_c (b,c) $set_sea_false
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Add unique index b_unique, index b and b_c stay stable.
--eval $set_var_true
--eval ALTER TABLE t1 ADD UNIQUE INDEX b_unique (b) $set_sea_true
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

# ----------------------------------------------------------------------------------------------------- #
--echo # Add/drop fulltext index, the whole table was rebuilt. fts always non-panda, index b and b_c depend on opt_panda.
# FTS_DOC_ID_INDEX can't be specified in DDL, so we don't test sea for this case.
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 ADD COLUMN tmp_str varchar(10) default 'default';
ALTER TABLE t1 ADD FULLTEXT INDEX tmp_fts (tmp_str);
--let $INDEX_NAME=tmp_fts
--let $IS_PANDA=0
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=FTS_DOC_ID_INDEX
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_COL=b
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=tmp_fts
--let $IS_PANDA=0
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=FTS_DOC_ID_INDEX
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_COL=b
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc


SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 DROP INDEX tmp_fts;
--let $INDEX_NAME=FTS_DOC_ID_INDEX
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_COL=b
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=FTS_DOC_ID_INDEX
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_COL=b
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

# Instant DDL can't change the hidden FTS_DOC_ID_INDEX index.
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 RENAME COLUMN a to aa;
ALTER TABLE t1 RENAME COLUMN aa to a;
--let $INDEX_NAME=FTS_DOC_ID_INDEX
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_COL=b
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=FTS_DOC_ID_INDEX
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_COL=b
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

# Can't do instant drop column because table has flag DICT_TF2_FTS_HAS_DOC_ID. Rebuild table.
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 DROP COLUMN tmp_str;
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 DROP INDEX b;
ALTER TABLE t1 ADD UNIQUE INDEX b (b);
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Add spatial index, spatial index always non-panda, index b and b_c stay stable.
ALTER TABLE t1 DROP INDEX b_c;
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 ADD COLUMN tmp_geo GEOMETRY SRID 4326;
UPDATE t1 SET tmp_geo = ST_GeomFromText('POINT(0 0)', 4326) WHERE tmp_geo IS NULL;
ALTER TABLE t1 MODIFY tmp_geo GEOMETRY NOT NULL SRID 4326;
--eval $set_var_false
--eval ALTER TABLE t1 ADD UNIQUE INDEX b_c(b,c) $set_sea_false
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 ADD SPATIAL INDEX tmp_spatial (tmp_geo);
--let $INDEX_NAME=tmp_spatial
--let $IS_PANDA=0
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_COL=b
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=tmp_spatial
--let $IS_PANDA=0
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_COL=b
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 DROP INDEX tmp_spatial;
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


ALTER TABLE t1 DROP COLUMN tmp_geo;
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #


--echo # ------------------------- Clean up --------------------------------------------------
--let $restart_parameters=
drop table t1;
