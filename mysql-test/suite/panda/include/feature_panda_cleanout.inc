--source include/have_debug.inc

--echo #
--echo # Test panda cleanout.
--echo #

--source suite/innodb_gcn/include/init_conn_base_seq.inc

select @@innodb_page_size;
select @@innodb_default_row_format;
create table t1 (id int primary key, c1 int, c2 int, unique key(c1), key(c2));

set global innodb_commit_cleanout_max_rows=0;
set global innodb_txn_cleanout_disable=1;
set global innodb_purge_stop_now=ON;

call dbms_stat.flush_cleanout();

begin;
insert into t1 values (1, 10, 100);
insert into t1 values (2, 20, 200);
insert into t1 values (3, 30, 300);
insert into t1 values (4, 40, 400);
insert into t1 values (5, 50, 500);
insert into t1 values (6, 60, 600);
insert into t1 values (7, 70, 700);
insert into t1 values (8, 80, 800);
insert into t1 values (9, 90, 900);
insert into t1 values (10, 100, 1000);
commit;

set global innodb_lizard_stat_enabled=on;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

set global innodb_commit_cleanout_max_rows=10;
set global innodb_txn_cleanout_disable=0;

--echo
--echo #### scan cleanout panda records ####
select c1, id from t1 force index(c1);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

select c1, id from t1 force index(c1);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

select c1, id from t1 force index(c1);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

select c1, id from t1 force index(c1);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

--echo
--echo #### no more panda records need to be cleaned out ####
select c1, id from t1 force index(c1);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

--echo
--echo #### scan cleanout lizard records ####
select * from t1 force index(c1);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

select * from t1 force index(c1);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

select * from t1;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

select * from t1;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

--echo
--echo #### no more lizard records need to be cleaned out ####
select * from t1;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

--echo
--echo #### commit cleanout lizard / panda records ####
# update: delete-mark old + insert new (3 rows)
update t1 set c1 = 0 where id = 1;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

# update: delete-mark old + insert new(insert by modify) (3 rows)
update t1 set c1 = 10 where id = 1;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

# update: non-uk update (1 rows)
update t1 set c2 = 200 where id = 1;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

# update: delete (2 rows)
delete from t1 where id = 1;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

# insert: insert by modify (2 rows)
insert into t1 values (1, 10, 100);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

# update: update by modify (3 rows)
update t1 set id = 0 where c1=10;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

--echo
--echo #### scan cleanout via global query ####
xa start 'XID(1,1)';
update t1 set c1 = c1 + 1 where id <= 4; # 3 records modified for each row
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq =@base_seq + 10;
xa commit 'XID(1,1)';
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

set global innodb_commit_cleanout_max_rows=0;
select id, c1 from t1 as of gcn @base_seq + 11 force index(c1);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

select * from t1 as of gcn @base_seq + 11 force index(c1);
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

--echo
--echo #### cleanout redo ####
set global innodb_commit_cleanout_max_rows=0;
update t1 set id = 500 where c1 = 50;

SET GLOBAL innodb_log_checkpoint_now = ON;
SET GLOBAL innodb_cleanout_write_redo = false;

SET GLOBAL innodb_checkpoint_disabled=1;
SET global DEBUG='+d,crash_after_panda_cleanout';
--source include/expect_crash.inc
--error CR_SERVER_LOST
select id, c1 from t1 force index(c1);


sleep 3;

# We expect a restart.
--exec echo "restart" > $MYSQLTEST_VARDIR/tmp/mysqld.1.expect

--enable_reconnect
--source include/wait_until_connected_again.inc
connection default;
SET global DEBUG='-d,crash_after_panda_cleanout';
set global innodb_lizard_stat_enabled=on;
SET GLOBAL innodb_cleanout_write_redo = true;
select id, c1 from t1 force index(c1) where c1 = 50;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

set global innodb_commit_cleanout_max_rows=0;
update t1 set id = 600 where c1 = 60;
SET GLOBAL innodb_log_checkpoint_now = ON;

SET GLOBAL innodb_checkpoint_disabled=1;
SET global DEBUG='+d,crash_after_panda_cleanout';
--source include/expect_crash.inc
--error CR_SERVER_LOST
select id, c1 from t1 force index(c1);

sleep 3;

# We expect a restart.
--exec echo "restart" > $MYSQLTEST_VARDIR/tmp/mysqld.1.expect

--enable_reconnect
--source include/wait_until_connected_again.inc
connection default;
SET global DEBUG='-d,crash_after_panda_cleanout';
set global innodb_lizard_stat_enabled=on;
select id, c1 from t1 force index(c1) where  c1 = 60;
show status like '%cleanout_txn%';
show status like '%commit_cleanout_c%';
call dbms_stat.flush_cleanout();

drop table t1;
set global innodb_commit_cleanout_max_rows=default;
set global innodb_txn_cleanout_disable=default;
set global innodb_lizard_stat_enabled=default;
set global innodb_purge_run_now=on;
set global innodb_checkpoint_disabled=default;
SET GLOBAL innodb_cleanout_write_redo = default;
