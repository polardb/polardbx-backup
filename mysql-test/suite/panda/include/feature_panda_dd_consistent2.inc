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

--let $restart_parameters=restart:--loose_innodb_lizard_stat_enabled=1

set global innodb_lizard_stat_enabled=on;
set opt_index_format_panda_enabled=true;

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

--echo # index b option stays panda_index.
--let $SCHEMA_NAME=test
--let $TABLE_NAME=t1
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--let $INDEX_COL_MIN_VAL=0
--let $INDEX_COL_MAX_VAL=100
--let $IS_PARTITION=0
--source suite/panda/include/panda_dd_consistent.inc

# ----------------------------------------------------------------------------------------------------- #
--echo # create new index b_c within opt_panda =false, b_c option stays normal index, b stays panda index.
--eval $set_var_false
--eval CREATE UNIQUE INDEX b_c ON t1(b,c) $set_sea_false;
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
--echo # the following all kinds of ddl test case unit assume that at the beginning, index b is panda and index b_c isn't.
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Rename an existing index b_c to bc_renamed, verify panda option consistency.
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 RENAME INDEX b_c TO bc_renamed;
--let $INDEX_NAME=bc_renamed
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=bc_renamed
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 RENAME INDEX bc_renamed TO b_c;
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Modify column b's data type, indexes b and b_c will be rebuilt.
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 MODIFY COLUMN b BIGINT;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 MODIFY COLUMN b INT;
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

# Restore the original state of index b
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 DROP INDEX b;
ALTER TABLE t1 ADD UNIQUE INDEX b (b);
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Add CHECK constraint, only support Algorithm=copy, indexes b and b_c will be rebuilt.
--echo # Drop CHECK constraint, support Algorithm=inplate, indexes b and b_c stay stable.
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 ADD CONSTRAINT chk_b CHECK (b > 0);
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 DROP CHECK chk_b;
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

# Restore the original state of the indexes
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 DROP INDEX b;
ALTER TABLE t1 ADD UNIQUE INDEX b (b);
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Add a virtual column, indexes b and b_c stay stable. Default algorithm is INSTANT (if possible).
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 ADD COLUMN v_col INT AS (a + b) VIRTUAL;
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

--echo # Change the expression of the virtual column, default algorithm is copy
ALTER TABLE t1 MODIFY COLUMN v_col INT AS (a * b) VIRTUAL;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

--echo # Drop the virtual column, default algorithm is INSTANT (if possible)
ALTER TABLE t1 DROP COLUMN v_col;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

# Restore the original state of the indexes
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 DROP INDEX b_c;
ALTER TABLE t1 ADD UNIQUE INDEX b_c (b, c);
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Add and drop an AUTO_INCREMENT column as a non-primary key, indexes b and b_c stay stable.
--echo # Default algorithm is INPLACE (if possible).
# Step 1: Add new AUTO_INCREMENT column without making it a primary key. Rebuild the whole table.
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 
  ADD COLUMN tmp_ai INT AUTO_INCREMENT, 
  ADD UNIQUE INDEX tmp_ai_idx(tmp_ai), ALGORITHM=INPLACE;
--let $INDEX_NAME=tmp_ai_idx
--let $IS_PANDA=1
--let $INDEX_COL=tmp_ai
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=tmp_ai_idx
--let $IS_PANDA=1
--let $INDEX_COL=tmp_ai
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

# Step 2: Drop the AUTO_INCREMENT column and the unique index, rebuild the whole table.
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 
  DROP INDEX tmp_ai_idx, 
  DROP COLUMN tmp_ai, ALGORITHM=INPLACE;
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

# Restore the original state of the indexes
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 DROP INDEX b;
ALTER TABLE t1 ADD UNIQUE INDEX b (b);
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Toggle index visibility and verify the panda option for index b and b_c.

# Step 1: Set the original state and create a new invisible index.
SET opt_index_format_panda_enabled=true;
CREATE UNIQUE INDEX tmp_idx ON t1(c) INVISIBLE;
--let $INDEX_NAME=tmp_idx
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=tmp_idx
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

# Step 2: Change index tmp_idx to visible.
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 ALTER INDEX tmp_idx VISIBLE;
--let $INDEX_NAME=tmp_idx
--let $IS_PANDA=1
--let $INDEX_COL=c
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=tmp_idx
--let $IS_PANDA=1
--let $INDEX_COL=c
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

# Step 3: Change index b to invisible.
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 ALTER INDEX b INVISIBLE;
--let $INDEX_NAME=tmp_idx
--let $IS_PANDA=1
--let $INDEX_COL=c
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=tmp_idx
--let $IS_PANDA=1
--let $INDEX_COL=c
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc

# Step 4: Restore
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 DROP INDEX tmp_idx;
ALTER TABLE t1 ALTER INDEX b VISIBLE;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--let $INDEX_COL=b
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Add and drop a foreign key, ensure indexes b and b_c are not affected.

# Step 1: Creating a referenced table t2.
CREATE TABLE t2 (
  id INT NOT NULL PRIMARY KEY,
  ref_data VARCHAR(255)
) ENGINE=InnoDB;
INSERT INTO t2 (id, ref_data) VALUES (1, 'data1'), (2, 'data2'), (3, 'data3'), (4, 'data4'), (5, 'data5'), (6, 'data6'), (7, 'data7');

# Step 2: Adding a foreign key constraint. Rebuild the whole table
SET opt_index_format_panda_enabled=true;
ALTER TABLE t1 ADD CONSTRAINT fk_t2 FOREIGN KEY (a) REFERENCES t2(id);
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

# Step 3: Dropping the foreign key constraint. No need to rebuild.
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 DROP CONSTRAINT fk_t2;
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc

# Cleanup - drop the referenced table t2.
DROP TABLE t2;

# Restore the original state of indexes.
SET opt_index_format_panda_enabled=false;
ALTER TABLE t1 DROP INDEX b_c;
ALTER TABLE t1 ADD UNIQUE INDEX b_c (b,c);
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Rename table, ensure indexes b and b_c are not affected.
SET opt_index_format_panda_enabled=true;
RENAME TABLE t1 TO t1_renamed;
--let $TABLE_NAME=t1_renamed
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
--source include/restart_mysqld.inc
--let $TABLE_NAME=t1_renamed
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc

SET opt_index_format_panda_enabled=false;
RENAME TABLE t1_renamed TO t1;
--let $TABLE_NAME=t1
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

# ----------------------------------------------------------------------------------------------------- #
--echo # Multi-valued indexes can't have panda

SET opt_index_format_panda_enabled=true;
CREATE TABLE t_multi (
  id INT PRIMARY KEY AUTO_INCREMENT,
  data JSON,
  UNIQUE INDEX multi_idx ((CAST(data->'$[*]' AS UNSIGNED ARRAY)))
);

INSERT INTO t_multi(data) VALUES
  ('[1, 2, 3]');

--let $INDEX_COL=
--let $INDEX_NAME=multi_idx
--let $IS_PANDA=0
--let $TABLE_NAME=t_multi
--source suite/panda/include/panda_dd_consistent.inc


DROP TABLE t_multi;
# ----------------------------------------------------------------------------------------------------- #

--echo # ------------------------- Clean up --------------------------------------------------
--let $restart_parameters=

