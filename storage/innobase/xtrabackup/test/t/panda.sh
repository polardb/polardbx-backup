. inc/common.sh

require_debug_server

function wait_until_no_task()
{
  # 监控正在执行的查询
  while true; do
      # 查询当前正在执行的查询数量
      COUNT=$($MYSQL $MYSQL_ARGS -sN -e \
          "SELECT COUNT(1) FROM information_schema.processlist WHERE info IS NOT NULL AND info NOT LIKE '%information_schema.processlist%';")

      # 如果没有正在执行的查询，退出循环
      if [ "$COUNT" -eq 0 ]; then
          echo "所有查询执行完毕"
          break
      fi

      # 输出当前正在执行的查询数量
      echo "当前正在执行的查询数量: $COUNT"

      # 等待 1 秒
      sleep 1
    done
}

mysqld_additional_args="--innodb_buffer_pool_size=6G --innodb_buffer_pool_instances=4 --innodb_redo_log_capacity=10G --enable_polarx_rpc=0"

backup_folder=${topdir}/backup_var
rm -rf ${backup_folder}
mkdir ${backup_folder}

start_server ${mysqld_additional_args}

echo "
set global transaction_isolation = 'read-committed';
set global innodb_lock_wait_timeout = 0;
set global autocommit = 1;

create table t1 (c1 int primary key, c2 int, c3 int, c4 varchar(256));
set opt_index_format_panda_enabled = 1;
alter table t1 add unique key panda_uk(c2, c4);
set opt_index_format_panda_enabled = 0;
alter table t1 add unique key non_panda_uk(c3, c4);

DELIMITER $$
CREATE PROCEDURE FillData(IN in_count INT)
BEGIN
  DECLARE counter INT DEFAULT 1;
  WHILE counter <= in_count DO
    SET @rand_range = 100000;

    REPLACE INTO t1 (c1, c2, c3, c4)
    VALUES (FLOOR(RAND() * @rand_range), FLOOR(RAND() * @rand_range), FLOOR(RAND() * @rand_range), repeat('#', 256));


    SET counter = counter + 1;
  END WHILE;
END$$
DELIMITER ;

DELIMITER $$
CREATE PROCEDURE DoDML(IN in_count INT)
BEGIN
  DECLARE counter INT DEFAULT 1;
  WHILE counter <= in_count DO
    SET @rand_range = 100000;

    SET @rand_value = FLOOR(RAND() * 1000);
    DELETE FROM t1 WHERE c1 = @rand_value;

    SET @rand_value = FLOOR(RAND() * 1000);
    REPLACE INTO t1 (c1, c2, c3, c4)
    VALUES (@rand_value, FLOOR(RAND() * @rand_range), FLOOR(RAND() * @rand_range), FLOOR(RAND() * @rand_range));

    SET @rand_value = FLOOR(RAND() * 1000);
    UPDATE IGNORE t1 SET c1 = FLOOR(RAND() * @rand_range) where c1 = @rand_value;

    SET @rand_value = FLOOR(RAND() * 1000);
    UPDATE IGNORE t1 SET c2 = FLOOR(RAND() * @rand_range) where c2 = @rand_value;

    SET @rand_value = FLOOR(RAND() * 1000);
    UPDATE IGNORE t1 SET c3 = FLOOR(RAND() * @rand_range) where c3 = @rand_value;

    SET @rand_value = FLOOR(RAND() * 1000);
    UPDATE IGNORE t1 SET c2 = NULL where c1 = @rand_value;

    SET @rand_value = FLOOR(RAND() * 1000);
    UPDATE IGNORE t1 SET c3 = NULL where c1 = @rand_value;

    SET @rand_value = FLOOR(RAND() * 1000);
    UPDATE IGNORE t1 SET c2 = FLOOR(RAND() * @rand_range) where c1 = @rand_value;

    SET @rand_value = FLOOR(RAND() * 1000);
    UPDATE IGNORE t1 SET c3 = FLOOR(RAND() * @rand_range) where c1 = @rand_value;

    SET counter = counter + 1;
  END WHILE;
END$$
DELIMITER ; " | $MYSQL $MYSQL_ARGS -Ns test

THREAD_COUNT=20
vlog "Filling Data..."
for ((i=0; i<THREAD_COUNT; i++)); do
  $MYSQL $MYSQL_ARGS -Ns test -e "CALL FillData(2000);" &
done

wait_until_no_task
vlog "Fill Data Finished"

echo "
SET GLOBAL innodb_buf_flush_list_now=ON;
SET GLOBAL innodb_log_checkpoint_now=ON;
SET GLOBAL innodb_checkpoint_disabled=true;
SET GLOBAL innodb_page_cleaner_disabled_debug=true; " | $MYSQL $MYSQL_ARGS -Ns test

vlog "Doing DML..."
for ((i=0; i<THREAD_COUNT; i++)); do
  $MYSQL $MYSQL_ARGS -Ns test -e "CALL DoDML(1000);" &
done

wait_until_no_task
vlog "Do DML Finished"

xtrabackup --backup --target-dir=${backup_folder} --core-file 2>&1 | tee $topdir/pxb.log
xtrabackup --prepare --target-dir=${backup_folder}

checksum1=`checksum_table test t1`
stop_server
rm -rf ${mysql_datadir}
xtrabackup --move-back --target-dir=${backup_folder}


start_server ${mysqld_additional_args}
checksum2=`checksum_table test t1`

vlog "Old checksum: $checksum1"
vlog "New checksum: $checksum2"

if [ "$checksum1" != "$checksum2" ]; then
  vlog "Checksums do not match"
  exit -1
fi

rm -rf ${backup_folder}

