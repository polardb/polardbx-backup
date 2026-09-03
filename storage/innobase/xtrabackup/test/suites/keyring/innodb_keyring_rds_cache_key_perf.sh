. inc/common.sh

require_server_version_higher_than 8.0.27
require_debug_server
require_debug_pxb_version

# Define keyring_args for RDS keyring plugin
keyring_args="--keyring_rds_kms_agent_cmd=${MYSQL_BASEDIR}/bin/kms_agent_mock  --keyring_rds_validate_cached_key=false"

# Define mysqld extra my.cnf options
MYSQLD_EXTRA_MY_CNF_OPTS="
early-plugin-load=keyring_rds.so
keyring_rds_kms_agent_cmd=${MYSQL_BASEDIR}/bin/kms_agent_mock"

# Define global variables for backup and prepare durations
declare -g backup_duration prepare_duration

# Function to create encrypted tables
function create_encrypted_tables() {
    local num_tables=$1
    local batch_size=50  # Create tables in batches to avoid memory issues
    
    vlog "Creating $num_tables encrypted tables in batches of $batch_size..."
    
    for ((batch=0; batch<num_tables/batch_size; batch++)); do
        local start_idx=$((batch * batch_size))
        local end_idx=$((start_idx + batch_size - 1))
        
        vlog "Creating tables $start_idx to $end_idx..."
        
        # Generate SQL for this batch
        local sql=""
        for ((i=start_idx; i<=end_idx && i<num_tables; i++)); do
            sql="$sql
CALL dbms_keyring.generate_key();
CREATE TABLE t_enc_$i (
    id INT PRIMARY KEY,
    val VARCHAR(100),
    data TEXT,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
) ENCRYPTION='Y';
INSERT INTO t_enc_$i VALUES 
(1, 'test-data-$i-1', 'encrypted-content-$i-1', NOW()),
(2, 'test-data-$i-2', 'encrypted-content-$i-2', NOW());"
        done
        
        # Execute the batch
        mysql test <<EOF
$sql
EOF
        
        vlog "Completed batch $((batch+1)) of $((num_tables/batch_size))"
    done
    
    vlog "All $num_tables encrypted tables created successfully"
}

# Function to measure backup time with detailed breakdown
function measure_backup_time() {
    vlog "Starting backup process at $(date)"
    
    # Phase 1: Backup
    vlog "Phase 1: Starting backup..."
    local backup_start=$(date +%s.%N)
    
    rm -rf $topdir/backup
    mkdir -p $topdir/backup
    xtrabackup --backup --target-dir=$topdir/backup --xtrabackup-plugin-dir=${plugin_dir}
    
    local backup_end=$(date +%s.%N)
    backup_duration=$(echo "$backup_end - $backup_start" | bc -l)
    vlog "Phase 1: Backup completed in ${backup_duration} seconds"
    
    # Phase 2: Prepare
    vlog "Phase 2: Starting prepare..."
    local prepare_start=$(date +%s.%N)
    
    run_cmd $XB_BIN $XB_ARGS --xtrabackup-plugin-dir=${plugin_dir} --prepare \
      --target-dir=$topdir/backup ${keyring_args}
    
    local prepare_end=$(date +%s.%N)
    prepare_duration=$(echo "$prepare_end - $prepare_start" | bc -l)
    vlog "Phase 2: Prepare completed in ${prepare_duration} seconds"
    
    # Stop server
    stop_server
    
    # Remove old datadir and copy back
    rm -rf $mysql_datadir
    xtrabackup --copy-back --target-dir=$topdir/backup
    
    # Start server
    start_server
}

# Main test execution
vlog "------- ENCRYPTED TABLES PERFORMANCE TEST -------"

# Configuration
NUM_TABLES=1000

# Start the database
vlog "Starting MySQL server..."
start_server

# Set checkpoint flags
vlog "Setting checkpoint flags..."
mysql test <<EOF
SET GLOBAL innodb_checkpoint_disabled = 0;
SET GLOBAL innodb_page_cleaner_disabled_debug = 0;
SET GLOBAL innodb_log_checkpoint_now = 1;
EOF

# Create encrypted tables
vlog "Creating $NUM_TABLES encrypted tables..."
create_encrypted_tables $NUM_TABLES

# Wait for flush
vlog "Waiting for InnoDB flush..."
innodb_wait_for_flush_all

# Measure backup time and capture durations
vlog "Starting backup performance test..."
measure_backup_time

# Calculate total time and check performance threshold
total_time=$(echo "$backup_duration + $prepare_duration" | bc -l)

if (( $(echo "$total_time > 60" | bc -l) )); then
    vlog "ERROR: Performance test failed! Total time (${total_time}s) exceeds 60 second threshold"
    vlog "Backup duration: ${backup_duration}s"
    vlog "Prepare duration: ${prepare_duration}s"
    exit 1
fi

stop_server

# Output results
vlog "------- PERFORMANCE TEST RESULTS -------"
vlog "Number of encrypted tables: $NUM_TABLES"
vlog "Backup duration: ${backup_duration} seconds"
vlog "Prepare duration: ${prepare_duration} seconds"
vlog "Total backup + prepare time: ${total_time} seconds"
vlog "Performance test completed successfully" 