### Purpose ###
#
# This inc file is invoked from lizard.feature_panda_redo test case.
#
# We check that the redo logs are written and applied correctly 
# when panda index is enabled and disabled.
#
#
### Parameters ###
#
# $PREPARE_STATEMENTS       SQL for preparing.
# $PRODUCE_REDO_STATEMENTS  SQL for producing redo log.
# $CLEANUP_STATEMENTS       SQL for cleaning up.
# $EXTRA_ARGS               extra arguments for mysqld


--let $orig_opt_index_format_panda_enabled = `SELECT @@global.opt_index_format_panda_enabled`

--echo # 1. Test Panda mode enabled
SET opt_index_format_panda_enabled = on;
--eval $PREPARE_STATEMENTS
SET GLOBAL innodb_log_checkpoint_now=1;

--echo # 1.1 Produce redo log.
SET GLOBAL innodb_checkpoint_disabled=1;
--source include/no_checkpoint_start.inc
--eval $PRODUCE_REDO_STATEMENTS

--let CLEANUP_IF_CHECKPOINT=$CLEANUP_STATEMENTS;
--source include/no_checkpoint_end.inc

--echo # 1.2 Apply redo log within n_gfields when restarting and crash.
--error 137
--exec $MYSQLD_CMD $MYSQLD_ARGS $EXTRA_ARGS --debug=d,crash_if_panda_in_redo

--echo # 1.3 Apply redo log within n_gfields when restarting and no crash.
--let $restart_parameters=restart: $EXTRA_ARGS
--let $expect_crash_on_start=0
--source include/start_mysqld.inc

--echo # 1.4 Clean up
SET DEBUG = '-d,crash_if_panda_in_redo';
SET GLOBAL innodb_checkpoint_disabled=0;
--eval SET opt_index_format_panda_enabled= $orig_opt_index_format_panda_enabled
--eval $CLEANUP_STATEMENTS
