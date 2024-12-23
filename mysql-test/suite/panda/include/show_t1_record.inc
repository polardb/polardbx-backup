
--disable_query_log
--disable_result_log
--connect(con1,localhost,root,,)
connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
connection con1;

begin;
select c2 from t1 force index (c2) for update;

connection default;
--enable_query_log
--enable_result_log
select * from data_lock_view;
--disable_query_log
--disable_result_log

connection con1;
commit;

disconnect con1;

connection default;

--enable_query_log
--enable_result_log
