. inc/common.sh

mysqld_additional_args="--enable_polarx_rpc=0 --loose_enable_consensus=0"

backup_folder=${topdir}/backup_recover_from_old_uk_data
rm -rf ${backup_folder}
mkdir ${backup_folder}

WITHOUT_CHANGE_XPAXOS_PORT=1

start_server ${mysqld_additional_args}

run_cmd unzip -qo inc/old_v32_backup_data.zip -d $backup_folder

xtrabackup --prepare --target-dir=${backup_folder}

stop_server
rm -rf ${mysql_datadir}
xtrabackup --move-back --target-dir=${backup_folder}

# Server upgrade after restoring old backup data may take a long time
MYSQLD_START_TIMEOUT=600
start_server ${mysqld_additional_args}
checksum1=718932319
checksum2=`checksum_table test t1`

vlog "Old checksum: $checksum1"
vlog "New checksum: $checksum2"

if [ "$checksum1" != "$checksum2" ]; then
  vlog "Checksums do not match"
  exit -1
fi

rm -rf ${backup_folder}
WITHOUT_CHANGE_XPAXOS_PORT=
