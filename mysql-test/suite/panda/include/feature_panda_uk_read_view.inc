--source include/have_debug.inc

--connect (con1,localhost,root,,)
--connect (con2,localhost,root,,)
--connect (con3,localhost,root,,)
--connect (con4,localhost,root,,)
--connect (con5,localhost,root,,)
--connect (con6,localhost,root,,)
--connect (con7,localhost,root,,)

connection default;
create table t1 (id int primary key, c1 int, c2 int, unique key(c1), key(c2));
set global innodb_purge_stop_now=ON;

# insert 
insert into t1 values (1, 10, 100);

connection con1;
--echo 'T1'
SET AUTOCOMMIT=0;
SET SESSION TRANSACTION ISOLATION LEVEL READ COMMITTED;
BEGIN;
SELECT * FROM t1 force index(c1);

connection con2;
--echo 'T2'
SET AUTOCOMMIT=0;
SET SESSION TRANSACTION ISOLATION LEVEL REPEATABLE READ;
BEGIN;
SELECT * FROM t1 force index(c1);

connection default;
# update: delete-mark old + insert new
update t1 set c1 = 20 where id = 1;

connection con3;
--echo 'T3'
SET AUTOCOMMIT=0;
SET SESSION TRANSACTION ISOLATION LEVEL REPEATABLE READ;
BEGIN;
SELECT * FROM t1 force index(c1);


connection default;
# update: delete-mark old + insert new(insert by modify)
update t1 set c1 = 10 where id = 1;

connection con4;
--echo 'T4'
SET AUTOCOMMIT=0;
SET SESSION TRANSACTION ISOLATION LEVEL REPEATABLE READ;
BEGIN;
SELECT * FROM t1 force index(c1);

connection default;
# update: non-uk update
update t1 set c2 = 200 where id = 1;

connection con5;
--echo 'T5'
SET AUTOCOMMIT=0;
SET SESSION TRANSACTION ISOLATION LEVEL REPEATABLE READ;
BEGIN;
SELECT * FROM t1 force index(c1);

connection default;
# update: delete
delete from t1 where id = 1;

connection con6;
--echo 'T6'
SET AUTOCOMMIT=0;
SET SESSION TRANSACTION ISOLATION LEVEL REPEATABLE READ;
BEGIN;
SELECT * FROM t1 force index(c1);

connection default;
# insert: insert by modify
insert into t1 values (2, 10, 100);

connection con7;
--echo 'T7'
SET AUTOCOMMIT=0;
SET SESSION TRANSACTION ISOLATION LEVEL REPEATABLE READ;
BEGIN;
SELECT * FROM t1 force index(c1);

connection default;
# update: update by modify
update t1 set id = 0 where c1=10;
SELECT * FROM t1 force index(c1);

connection con1;
--echo
--echo 'T1'
select id,c1 from t1 force index(c1);
commit;

connection con2;
--echo
--echo 'T2'
select id,c1 from t1 force index(c1);
commit;

connection con3;
--echo
--echo 'T3'
select id,c1 from t1 force index(c1);
commit;

connection con4;
--echo
--echo 'T4'
select id,c1 from t1 force index(c1);
commit;

connection con5;
--echo
--echo 'T5'
select id,c1 from t1 force index(c1);
commit;

connection con6;
--echo
--echo 'T6'
select id,c1 from t1 force index(c1);
commit;

connection con7;
--echo
--echo 'T7'
select id,c1 from t1 force index(c1);
commit;

connection default;
drop table t1;
set global innodb_purge_run_now = ON;
