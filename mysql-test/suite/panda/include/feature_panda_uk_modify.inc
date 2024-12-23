--source include/have_debug.inc

create table t1 (id int primary key, c1 int, c2 int, unique key(c1), key(c2));

select @@innodb_page_size;
select @@innodb_default_row_format;
set global innodb_purge_stop_now=ON;

# insert by modify
insert into t1 values (1, 10, 100);
delete from t1 where id = 1;
insert into t1 values (2, 10, 100);
select id,c1 from t1 force index(c1);

# use uk without pk to search
truncate table t1;
insert into t1 values (1, 10, 100);
insert into t1 values (3, 30, 100);
delete from t1 where id = 3;
insert into t1 values (2, 30, 100);
select id,c1 from t1 force index(c1);

# use uk (NULL) + pk to search when insert
truncate table t1;
insert into t1 values (1, NULL, 100);
insert into t1 values (3, NULL, 100);
insert into t1 values (5, NULL, 100);
insert into t1 values (4, NULL, 100);
select id,c1 from t1 force index(c1);

# update by modify
truncate table t1;
insert into t1 values (1, 10, 100);
update t1 set id = id + 1;
select id,c1 from t1 force index(c1);

# update by insert delete when NULL uk
truncate table t1;
insert into t1 values (1, NULL, 100);
update t1 set id = id + 1;
select id,c1 from t1 force index(c1);

# insert duplicate check
truncate table t1;
insert into t1 values (1, 10, 100);
--error ER_DUP_ENTRY
insert into t1 values (2, 10, 100);

truncate table t1;
insert into t1 values (1, 10, 100);
delete from t1 where id = 1;
insert into t1 values (2, 10, 100);

#### purge ############
truncate table t1;
# insert by modify
set global innodb_purge_stop_now=ON;
insert into t1 values (1, 10, 100);
delete from t1 where id = 1;
insert into t1 values (2, 10, 100);
--source suite/innodb/include/force_purge.inc
select id,c1 from t1 force index(c1);

# insert and delete uk (NULL) + pk
truncate table t1;
#set global innodb_purge_stop_now=ON;
insert into t1 values (1, NULL, 100);
insert into t1 values (2, NULL, 100);
insert into t1 values (3, NULL, 100);
insert into t1 values (4, NULL, 100);
insert into t1 values (5, NULL, 100);
insert into t1 values (6, NULL, 100);
insert into t1 values (7, NULL, 100);
insert into t1 values (8, NULL, 100);
insert into t1 values (9, NULL, 100);
delete from t1 where c1 is null and id =5;
--source suite/innodb/include/force_purge.inc
select id,c1 from t1 force index(c1);

# update by insert delete
set global innodb_purge_stop_now=ON;
truncate table t1;
insert into t1 values (1, 10, 100);
update t1 set c1 = c1 + 1;
--source suite/innodb/include/force_purge.inc
select id,c1 from t1 force index(c1);

# update by insert delete when NULL uk
truncate table t1;
set global innodb_purge_stop_now=ON;
insert into t1 values (1, NULL, 100);
update t1 set id = id + 1;
--source suite/innodb/include/force_purge.inc
select id,c1 from t1 force index(c1);
drop table t1;

####### row log ###########
connect (con1,localhost,root,,);

# init (1, 10 )
# 1. add uk
# 2. insert (2, 10)
# 3. apply row log successfully
connection default;
create table t1 (id int primary key, c1 int);
insert into t1 values (1, 10);

SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD unique key (c1), ALGORITHM=INPLACE, LOCK=NONE

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
insert into t1 values (2, 20);
SET DEBUG_SYNC = 'now SIGNAL s2';

connection default;
--reap

select id,c1 from t1 force index(primary);
select id,c1 from t1 force index(c1);
drop table t1;


# init (1, 10), (2, 20), (3, 30)
# 1. add uk
# 2. delete (2, 20)
# 3. apply row log successfully
connection default;
create table t1 (id int primary key, c1 int);
insert into t1 values (1, 10);
insert into t1 values (2, 20);
insert into t1 values (3, 30);

SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD unique key (c1), ALGORITHM=INPLACE, LOCK=NONE

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
delete from t1 where id = 2;
SET DEBUG_SYNC = 'now SIGNAL s2';

connection default;
--reap

select id,c1 from t1 force index(c1);
select id,c1 from t1 force index(primary);
drop table t1;

# init (1, 10), (2, 20), (3, 30)
# 1. add uk
# 2. delete (2, 20)
# 3. apply row log successfully
connection default;
create table t1 (id int primary key, c1 int);
insert into t1 values (1, 10);
insert into t1 values (2, 20);
insert into t1 values (3, 30);
insert into t1 values (10, 100);

SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD unique key (c1), ALGORITHM=INPLACE, LOCK=NONE

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
update t1 set id = 8 where id = 2;
SET DEBUG_SYNC = 'now SIGNAL s2';

connection default;
--reap

select id,c1 from t1 force index(c1);
select id,c1 from t1 force index(primary);
drop table t1;

# init (1, 10)
# 1. add uk
# 2. insert (2, 10)
# 3. apply row log, found duplicate
connection default;
create table t1 (id int primary key, c1 int);
insert into t1 values (1, 10);

SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD unique key (c1), ALGORITHM=INPLACE, LOCK=NONE

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
insert into t1 values (2, 10);
SET DEBUG_SYNC = 'now SIGNAL s2';

--echo # connection default
connection default;
--error ER_DUP_ENTRY
--reap

select id,c1 from t1;
drop table t1;

# init (1, 10, 100)
# 1. add uk (c2)
# 2. insert (2, 10, 100), found uk dup on c1
# 3. del index(c1) (10, 2)
# 4. del index(c2) (100, 2), write row log
# 5. skip row log generated in step-4
connection default;
create table t1 (id int primary key, c1 int, c2 int, unique key (c1));
insert into t1 values (1, 10, 100);

SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'row_log_apply_before SIGNAL s1 WAIT_FOR s2';
--send ALTER TABLE t1 ADD unique key (c2), ALGORITHM=INPLACE, LOCK=NONE

connection con1;
SET DEBUG_SYNC = 'now WAIT_FOR s1';
--error ER_DUP_ENTRY
insert into t1 values (2, 10, 100);
SET DEBUG_SYNC = 'now SIGNAL s2';

connection default;
--reap

select id,c1,c2 from t1 force index(primary);
select id,c1 from t1 force index(c1);
select id,c2 from t1 force index(c2);
drop table t1;



DISCONNECT con1;
connection default;

--disable_warnings
drop table if exists t1;
--enable_warnings
