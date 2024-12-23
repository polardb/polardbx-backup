--source include/have_debug.inc
--source suite/innodb_gcn/include/init_conn_base_seq.inc

set global innodb_undo_retention = 9000;
set global innodb_inject_stress_test_for_panda=1;
create table t1 (id int primary key, c1 int, c2 int, unique key(c1), key(c2));
set global innodb_purge_stop_now=ON;

# insert
xa start 'XID(1,1)';
insert into t1 values (1, 10, 100);
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq =@base_seq + 10;
xa commit 'XID(1,1)';

# update: delete-mark old + insert new
xa start 'XID(1,1)';
update t1 set c1 = 20 where id = 1;
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq =@base_seq + 20;
xa commit 'XID(1,1)';

# update: delete-mark old + insert new(insert by modify)
xa start 'XID(1,1)';
update t1 set c1 = 10 where id = 1;
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq =@base_seq + 30;
xa commit 'XID(1,1)';

# update: non-uk update
xa start 'XID(1,1)';
update t1 set c2 = 200 where id = 1;
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq =@base_seq + 40;
xa commit 'XID(1,1)';

# update: delete
xa start 'XID(1,1)';
delete from t1 where id = 1;
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq =@base_seq + 50;
xa commit 'XID(1,1)';

# insert: insert by modify
xa start 'XID(1,1)';
insert into t1 values (2, 10, 100);
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq = @base_seq + 60;
xa commit 'XID(1,1)';

# update: update by modify
xa start 'XID(1,1)';
update t1 set id = 0 where c1=10;
xa end 'XID(1,1)';
xa prepare 'XID(1,1)';
set innodb_commit_seq = @base_seq + 70;
xa commit 'XID(1,1)';


connection default;
select * from t1;

select * from t1 as of gcn @base_seq + 1 force index(c1) where c1 > 0;

select * from t1 as of gcn @base_seq + 11 force index(c1) where c1 > 0;

select * from t1 as of gcn @base_seq + 21 force index(c1) where c1 > 0;

select * from t1 as of gcn @base_seq + 31 force index(c1) where c1 > 0;

select * from t1 as of gcn @base_seq + 41 force index(c1) where c1 > 0;

select * from t1 as of gcn @base_seq + 51 force index(c1) where c1 > 0;

select * from t1 as of gcn @base_seq + 61 force index(c1) where c1 > 0;

select * from t1 as of gcn @base_seq + 71 force index(c1) where c1 > 0;

connection default;
drop table t1;


--echo # Bug of note_max_trx_id
--let $base_seq = query_get_value(select @base_seq as base_seq, base_seq, 1)
create table t1 (id int primary key, c1 int, c2 int);
set innodb_commit_seq=@base_seq+100;
insert into t1 values (1,1,null), (3,3,null);

set innodb_commit_seq=@base_seq+110;
SET DEBUG_SYNC = 'RESET';
SET DEBUG_SYNC = 'before_ddl_par_scan SIGNAL s1 WAIT_FOR s2';
SET opt_index_format_panda_enabled=on;
--send ALTER TABLE t1 ADD unique key (c1,c2), ALGORITHM=INPLACE, LOCK=NONE


--connect(con1,localhost,root,'',)
connection con1;
--disable_query_log
--eval SET @base_seq = $base_seq
--enable_query_log
SET DEBUG_SYNC = 'now WAIT_FOR s1';
set innodb_commit_seq=@base_seq+120;
insert into t1 values (2, 1, null);
SET DEBUG_SYNC = 'now SIGNAL s2';

connection default;
--reap
select c1 from t1 as of gcn @base_seq+100 force index(primary) where c1=1;

--echo # as of gcn before ddl should fail
--error ER_AS_OF_TABLE_DEF_CHANGED
select c1 from t1 as of gcn @base_seq+100 force index(`c1`) where c1=1;

drop table t1;
set global innodb_undo_retention = default;
set global innodb_purge_run_now = ON;
