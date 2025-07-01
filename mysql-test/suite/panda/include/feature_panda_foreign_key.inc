--source include/have_debug.inc

# stop page cleaner to ensure the result is stable
SET GLOBAL innodb_page_cleaner_disabled_debug = 1;

connect (con1,localhost,root,,);
connect (con2,localhost,root,,);

--echo ###############################
--echo # RR + insert + cmp=0 + non-del-mark
--echo ###############################
CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    INDEX par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
        ON DELETE CASCADE
        ON UPDATE CASCADE
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
begin;
insert into child values (20, 2);

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;

--echo ###############################
--echo # RR + insert + cmp=0 + del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

set global innodb_undo_retention = 900;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    INDEX par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
        ON DELETE CASCADE
        ON UPDATE CASCADE
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);
delete from parent where id = 2;

connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
begin;
--error ER_NO_REFERENCED_ROW_2
insert into child values (20, 2);

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;


set global innodb_undo_retention = default;

--echo ###############################
--echo # RR + insert + cmp<0
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    INDEX par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
        ON DELETE CASCADE
        ON UPDATE CASCADE
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (3, 3);
insert into parent values (5, 5);

connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
begin;
--error ER_NO_REFERENCED_ROW_2
insert into child values (40, 4);

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;


--echo ###############################
--echo # RC + insert + cmp=0 + non-del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    INDEX par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
        ON DELETE CASCADE
        ON UPDATE CASCADE
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
insert into child values (20, 2);

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;

--echo ###############################
--echo # RC + insert + cmp=0 + del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

set global innodb_undo_retention = 900;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    INDEX par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
        ON DELETE CASCADE
        ON UPDATE CASCADE
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);
delete from parent where id = 2;

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
--error ER_NO_REFERENCED_ROW_2
insert into child values (20, 2);

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;

set global innodb_undo_retention = default;

--echo ###############################
--echo # RC + insert + cmp<0
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    INDEX par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
        ON DELETE CASCADE
        ON UPDATE CASCADE
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (3, 3);
insert into parent values (5, 5);

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
--error ER_NO_REFERENCED_ROW_2
insert into child values (40, 4);

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;



--echo ###############################
--echo # DELETE
--echo ###############################
--echo ###############################
--echo # RR + delete + cmp=0 + non-del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

insert into child values (10, 1);
insert into child values (20, 2);
insert into child values (30, 3);

connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
begin;
--error ER_ROW_IS_REFERENCED_2
delete from parent where id = 2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;

--echo ###############################
--echo # RR + delete + cmp=0 + del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

set global innodb_undo_retention = 900;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

insert into child values (10, 1);
insert into child values (20, 2);
insert into child values (30, 3);
delete from child where id = 20;

connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
begin;
delete from parent where id = 2;

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;


set global innodb_undo_retention = default;

--echo ###############################
--echo # RR + delete + cmp<0
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (3, 3);
insert into parent values (5, 5);
insert into parent values (7, 7);

insert into child values (10, 1);
insert into child values (50, 5);
insert into child values (70, 7);

connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
begin;
delete from parent where id = 3;

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;


--echo ###############################
--echo # RC + delete + cmp=0 + non-del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

insert into child values (10, 1);
insert into child values (20, 2);
insert into child values (30, 3);

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
--error ER_ROW_IS_REFERENCED_2
delete from parent where id = 2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;

--echo ###############################
--echo # RC + delete + cmp=0 + del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

set global innodb_undo_retention = 900;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

insert into child values (10, 1);
insert into child values (20, 2);
insert into child values (30, 3);
delete from child where id = 20;

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
delete from parent where id = 2;

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;


set global innodb_undo_retention = default;

--echo ###############################
--echo # RC + delete + cmp<0
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (3, 3);
insert into parent values (5, 5);
insert into parent values (7, 7);

insert into child values (10, 1);
insert into child values (50, 5);
insert into child values (70, 7);

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
delete from parent where id = 3;

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;

--echo ###############################
--echo # UPDATE
--echo ###############################
--echo ###############################
--echo # RR + update + cmp=0 + non-del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

insert into child values (10, 1);
insert into child values (20, 2);
insert into child values (30, 3);

connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
begin;
--error ER_ROW_IS_REFERENCED_2
update parent set id = 4 where id = 2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;

--echo ###############################
--echo # RR + update + cmp=0 + del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

set global innodb_undo_retention = 900;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

insert into child values (10, 1);
insert into child values (20, 2);
insert into child values (30, 3);
delete from child where id = 20;

connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
begin;
update parent set id = 4 where id = 2;

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;


set global innodb_undo_retention = default;

--echo ###############################
--echo # RR + update + cmp<0
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (3, 3);
insert into parent values (5, 5);
insert into parent values (7, 7);

insert into child values (10, 1);
insert into child values (50, 5);
insert into child values (70, 7);

connection con1;
set session transaction_isolation = 'REPEATABLE-READ';
begin;
update parent set id = 8 where id = 3;

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;


--echo ###############################
--echo # RC + update + cmp=0 + non-del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

insert into child values (10, 1);
insert into child values (20, 2);
insert into child values (30, 3);

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
--error ER_ROW_IS_REFERENCED_2
update parent set id = 4 where id = 2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;

--echo ###############################
--echo # RC + update + cmp=0 + del-mark
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

set global innodb_undo_retention = 900;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (2, 2);
insert into parent values (3, 3);

insert into child values (10, 1);
insert into child values (20, 2);
insert into child values (30, 3);
delete from child where id = 20;

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
update parent set id = 4 where id = 2;

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;


set global innodb_undo_retention = default;

--echo ###############################
--echo # RC + update + cmp<0
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1);
insert into parent values (3, 3);
insert into parent values (5, 5);
insert into parent values (7, 7);

insert into child values (10, 1);
insert into child values (50, 5);
insert into child values (70, 7);

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
update parent set id = 8 where id = 3;

connection con2;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con1;
commit;

--echo ###############################
--echo # FK check will convert implict lock.
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    pad int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1, 10);

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
delete from parent where inc = 1;
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';

connection con2;
begin;
--send
insert into child values (10, 1);

connection con1;
--disable_query_log
--disable_result_log
select sleep(1);
--enable_query_log
--enable_result_log
select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';
commit;

connection con2;
--error ER_NO_REFERENCED_ROW_2
--reap
commit;

--echo ###############################
--echo # FK check can not convert implict lock if the index is not modified.
--echo ###############################
DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

CREATE TABLE parent (
    inc INT auto_increment,
    id int,
    pad int,
    PRIMARY KEY (inc),
    UNIQUE KEY(id)
) ENGINE=INNODB;

CREATE TABLE child (
    id INT PRIMARY KEY,
    parent_id INT,
    UNIQUE KEY par_ind (parent_id),
    FOREIGN KEY (parent_id)
        REFERENCES parent(id)
) ENGINE=INNODB;

insert into parent values (1, 1, 10);

connection con1;
set session transaction_isolation = 'READ-COMMITTED';
begin;
update parent set pad = 15 where inc = 1;

connection con2;
begin;
insert into child values (10, 1);

select OBJECT_NAME, index_name, lock_mode, lock_data, lock_status from performance_schema.data_locks where OBJECT_NAME = 'parent' or OBJECT_NAME = 'child';
commit;

connection con1;
commit;

DROP TABLE IF EXISTS child;
DROP TABLE IF EXISTS parent;

SET GLOBAL innodb_page_cleaner_disabled_debug = 0;
