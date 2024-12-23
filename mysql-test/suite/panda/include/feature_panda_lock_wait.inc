##########################################
## This test case is to test all kinds of lock wait situations in panda index.
##########################################

connect (con1,localhost,root,,);

connection default;
CREATE TABLE t1 (id INT PRIMARY KEY, k INT UNIQUE);
INSERT INTO t1 VALUES (1,1);
BEGIN;
SELECT k FROM t1 FORCE INDEX (k) WHERE k=1 FOR SHARE;

connection con1;
--send UPDATE t1 SET id=2 WHERE id=1;

connection default;
COMMIT;

connection con1;
--reap


#Cleanup
DROP TABLE t1;
disconnect con1;
