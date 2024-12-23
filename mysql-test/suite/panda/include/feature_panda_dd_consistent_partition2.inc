--source include/have_debug.inc

--echo #
--echo # Test page_types in dd and in storage are consistent with all kinds of ddl.
--echo #

--let $restart_parameters=restart:--loose_innodb_lizard_stat_enabled=1

set global innodb_lizard_stat_enabled=on;
set opt_index_format_panda_enabled=true;
--let $FULL_TABLE_NAME=t1#p#p0
--let $INDEX_COL_MIN_VAL=0
--let $INDEX_COL_MAX_VAL=2
--let $IS_PARTITION=1
--let $PK_COL=a
--let $SCHEMA_NAME=test
--let $TABLE_NAME=t1
--let $INDEX_COL=b

# ------------------------------------------------------------------------------------------------------------------------- #
# ####
# The following cases are from feature_panda_dd_consistent2.test
# ####
# ------------------------------------------------------------------------------------------------------------------------- #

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
ALTER TABLE t1 ADD UNIQUE INDEX b (b,a);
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
ALTER TABLE t1 ADD UNIQUE INDEX b (b,a);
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
ALTER TABLE t1 ADD UNIQUE INDEX b_c (b, c,a);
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
  ADD UNIQUE INDEX tmp_ai_idx(tmp_ai,a), ALGORITHM=INPLACE;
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
ALTER TABLE t1 ADD UNIQUE INDEX b (b,a);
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
CREATE UNIQUE INDEX tmp_idx ON t1(c,a) INVISIBLE;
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
--echo # Rename table, ensure indexes b and b_c are not affected.
SET opt_index_format_panda_enabled=true;
RENAME TABLE t1 TO t1_renamed;
--let FULL_TABLE_NAME=t1_renamed#p#p0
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
--let FULL_TABLE_NAME=t1#p#p0
--let $TABLE_NAME=t1
--let $INDEX_NAME=b
--let $IS_PANDA=1
--source suite/panda/include/panda_dd_consistent.inc
--let $INDEX_NAME=b_c
--let $IS_PANDA=0
--source suite/panda/include/panda_dd_consistent.inc
# ----------------------------------------------------------------------------------------------------- #

--echo # ------------------------- Clean up --------------------------------------------------

--let $FULL_TABLE_NAME=
--let $restart_parameters=
