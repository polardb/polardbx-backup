#
# Basic test of InnoDB encryption support
#
. inc/common.sh

skip_test "--prepare --export is temporarily disabled (TODO: re-enable after export cfg_version support for DN is implemented)"

. inc/keyring_common.sh
require_server_version_higher_than 8.0.23
KEYRING_TYPE=("both")

. inc/keyring_file.sh
vlog "-- Starting main test with ${KEYRING_TYPE} --"
test_do "ENCRYPTION='y'" "top-secret" ${KEYRING_TYPE}
test_do "ENCRYPTION='y' ROW_FORMAT=COMPRESSED" "none"  ${KEYRING_TYPE}
test_do "ENCRYPTION='y' COMPRESSION='lz4'" "none"  ${KEYRING_TYPE}
keyring_extra_tests

vlog "-- Finished main test with ${KEYRING_TYPE} --"
