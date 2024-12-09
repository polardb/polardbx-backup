. inc/common.sh

mysqld_additional_args="--enable_polarx_rpc=0 --local_infile=1"

backup_folder=${topdir}/backup

start_server ${mysqld_additional_args}

echo "
create table CJK_C (id int primary key auto_increment, val text CHARACTER SET gb18030_2022);
create table CJK_F (id int primary key auto_increment, val text CHARACTER SET gb18030_2022);
create table CJK_E (id int primary key auto_increment, val text CHARACTER SET gb18030_2022);

" | $MYSQL $MYSQL_ARGS -Ns test

echo "
load data local infile 'inc/CJK-C.txt' into table CJK_C CHARACTER SET gb18030_2022 LINES TERMINATED BY '\r\n' (val);
load data local infile 'inc/CJK-F.txt' into table CJK_F CHARACTER SET gb18030_2022 LINES TERMINATED BY '\r\n' (val);
load data local infile 'inc/CJK-E.txt' into table CJK_E CHARACTER SET gb18030_2022 LINES TERMINATED BY '\r\n' (val);
" | $MYSQL $MYSQL_ARGS -Ns --local-infile=1 test

echo "
show charset;
set names utf8mb4;
select val from CJK_C order by id;
select val from CJK_F order by id;
select val from CJK_E order by id;
select hex(val) from CJK_C order by id;
select hex(val) from CJK_F order by id;
select hex(val) from CJK_E order by id;
select val from CJK_C where val like '%𪥀%';
select val from CJK_C where instr(val, '𪥀');
select val from CJK_C where val = '𪤼𪤽𪤾𪤿𪥀𪥁𪥂𪥃𪥄𪥅';
select val from CJK_C order by val desc limit 1;
select count(*) from CJK_C a join CJK_C b where a.val=b.val;
select val from CJK_F where val like '%𪥀%';
select val from CJK_F where instr(val, '𪥀');
select val from CJK_F where val = '𪤼𪤽𪤾𪤿𪥀𪥁𪥂𪥃𪥄𪥅';
select val from CJK_F order by val desc limit 1;
select count(*) from CJK_F a join CJK_F b where a.val=b.val;
select val from CJK_E where val like '%𪥀%';
select val from CJK_E where instr(val, '𪥀');
select val from CJK_E where val = '𪤼𪤽𪤾𪤿𪥀𪥁𪥂𪥃𪥄𪥅';
select val from CJK_E order by val desc limit 1;
select count(*) from CJK_E a join CJK_E b where a.val=b.val;
" | $MYSQL $MYSQL_ARGS -Ns test 2>&1 | awk '{$4=""; $5=""; $NF=""; print $0}' | sed 's/  */ /g; s/^ //; s/ $//' | tee $topdir/expect.result

xtrabackup --backup --target-dir=${backup_folder} 2>&1 | tee $topdir/pxb.log
xtrabackup --prepare --target-dir=${backup_folder}

checksum_c_old=`checksum_table test CJK_C`
checksum_f_old=`checksum_table test CJK_F`
checksum_e_old=`checksum_table test CJK_E`
stop_server
rm -rf ${mysql_datadir}
xtrabackup --move-back --target-dir=${backup_folder}

start_server ${mysqld_additional_args}
checksum_c_new=`checksum_table test CJK_C`
checksum_f_new=`checksum_table test CJK_F`
checksum_e_new=`checksum_table test CJK_E`


vlog "Old checksum: $checksum_c_old $checksum_f_old $checksum_e_old"
vlog "New checksum: $checksum_c_new $checksum_f_new $checksum_e_new"

if [ "$checksum_c_old" != "$checksum_c_new" -o "$checksum_f_old" != "$checksum_f_new" -o "$checksum_e_old" != "$checksum_e_new" ]; then
  vlog "Checksums do not match"
  exit -1
fi

echo "
show charset;
set names utf8mb4;
select val from CJK_C order by id;
select val from CJK_F order by id;
select val from CJK_E order by id;
select hex(val) from CJK_C order by id;
select hex(val) from CJK_F order by id;
select hex(val) from CJK_E order by id;
select val from CJK_C where val like '%𪥀%';
select val from CJK_C where instr(val, '𪥀');
select val from CJK_C where val = '𪤼𪤽𪤾𪤿𪥀𪥁𪥂𪥃𪥄𪥅';
select val from CJK_C order by val desc limit 1;
select count(*) from CJK_C a join CJK_C b where a.val=b.val;
select val from CJK_F where val like '%𪥀%';
select val from CJK_F where instr(val, '𪥀');
select val from CJK_F where val = '𪤼𪤽𪤾𪤿𪥀𪥁𪥂𪥃𪥄𪥅';
select val from CJK_F order by val desc limit 1;
select count(*) from CJK_F a join CJK_F b where a.val=b.val;
select val from CJK_E where val like '%𪥀%';
select val from CJK_E where instr(val, '𪥀');
select val from CJK_E where val = '𪤼𪤽𪤾𪤿𪥀𪥁𪥂𪥃𪥄𪥅';
select val from CJK_E order by val desc limit 1;
select count(*) from CJK_E a join CJK_E b where a.val=b.val;
" | $MYSQL $MYSQL_ARGS -Ns test 2>&1 | awk '{$4=""; $5=""; $NF=""; print $0}' | sed 's/  */ /g; s/^ //; s/ $//' | tee $topdir/actual.result

if diff -q "$topdir/expect.result" "$topdir/actual.result" > /dev/null; then
  vlog "check success !"
else
  vlog "check failed !"
  exit -1
fi

