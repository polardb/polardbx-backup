### Purpose ###
#
# We check the page_type in dd and the real page_type in storage are consistent.
#
### Parameters ###
#
#
# $SCHEMA_NAME
# $TABLE_NAME
# $FULL_TABLE_NAME
# $INDEX_NAME
# $IS_PARTITION
# $PK_COL
# $INDEX_COL          column name of the index
# $INDEX_COL_MIN_VAL  minimum value of the index column
# $INDEX_COL_MAX_VAL  maximum value of the index column
# $IS_PANDA           1 or 0, the specified index should be panda or not

--source include/have_debug.inc

# Execute the query and store the result into a user variable
--disable_result_log
--disable_query_log
--let $tmp_table_name=$TABLE_NAME
if($FULL_TABLE_NAME){
  --let $tmp_table_name = $FULL_TABLE_NAME
}

--let $dd_page_type = query_get_value(SELECT INDEX_PAGE_TYPE FROM information_schema.innodb_index_status WHERE SCHEMA_NAME = '$SCHEMA_NAME' AND TABLE_NAME = '$tmp_table_name' AND INDEX_NAME = '$INDEX_NAME', INDEX_PAGE_TYPE, 1)
--let $dd_is_panda = 0
if($dd_page_type==PANDA_INDEX){
  --let $dd_is_panda = 1
}
--let $assert_pass = 0
if($IS_PANDA==$dd_is_panda){
  --let $assert_pass = 1
}
# Assert that the page_type in dd is equal to $IS_PANDA
--let $assert_text = The page_type $dd_page_type for $SCHEMA_NAME.$TABLE_NAME.$INDEX_NAME should match the expected is_panda=$IS_PANDA condition
--let $assert_cond = $assert_pass = 1
--source include/assert.inc

# Test actual page_type.
if ($INDEX_COL!='') {
  call dbms_stat.flush_gpp();
  SET debug='+d,ib_skip_check_page_max_trx_id';
  if ($IS_PARTITION==1) {
    --eval select $INDEX_COL from $SCHEMA_NAME.$TABLE_NAME force index ($INDEX_NAME) where $PK_COL>=$INDEX_COL_MIN_VAL and $PK_COL<=$INDEX_COL_MAX_VAL and $INDEX_COL >= $INDEX_COL_MIN_VAL and $INDEX_COL <= $INDEX_COL_MAX_VAL for SHARE;
  }
  if ($IS_PARTITION==0) {
    --eval select $INDEX_COL from $SCHEMA_NAME.$TABLE_NAME force index ($INDEX_NAME) where $INDEX_COL >= $INDEX_COL_MIN_VAL and $INDEX_COL <= $INDEX_COL_MAX_VAL for SHARE;
  }

  --let $guess_hit= query_get_value(show status like "Lizard_index_lock_guess_clust_hit", Value, 1)
  --let $guess_miss=query_get_value(show status like "Lizard_index_lock_guess_clust_miss", Value, 1)
  --let $actual_is_panda=1
  if($guess_hit!=0){
    --let $actual_is_panda=0
  }
  if($guess_miss!=0){
    --let $actual_is_panda=0
  }

  --let $assert_pass=0
  if($actual_is_panda == $IS_PANDA){
    --let $assert_pass = 1
  }

  --let $assert_text = The actual is_panda=$actual_is_panda for $SCHEMA_NAME.$TABLE_NAME.$INDEX_NAME should match the expected is_panda=$IS_PANDA condition
  --let $assert_cond = $assert_pass = 1
  --source include/assert.inc
  SET debug='-d,ib_skip_check_page_max_trx_id';
}

# Clean up
--enable_result_log
--enable_query_log

